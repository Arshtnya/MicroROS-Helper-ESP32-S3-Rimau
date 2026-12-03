#include "MicroRosHelper.h"
#include <string.h>
#include <micro_ros_arduino.h>
#include <rcl/rcl.h>
#include <rclc/rclc.h>
#include <rclc/executor.h>
#include <rmw_microros/rmw_microros.h>
#include <std_msgs/msg/int32.h>
#include <std_msgs/msg/float32.h>
#include <std_msgs/msg/bool.h>
#include <std_msgs/msg/string.h>

#define MAX_PUBS 8
#define MAX_SUBS 8

enum Kind { K_INT, K_FLOAT, K_BOOL, K_STR };

struct PubSlot {
  const char* topic;
  Kind kind;
  rcl_publisher_t h;
  bool up;
};

struct SubSlot {
  const char* topic;
  Kind kind;
  rcl_subscription_t h;
  bool up;
  void* cb;
  std_msgs__msg__Int32 mi;
  std_msgs__msg__Float32 mf;
  std_msgs__msg__Bool mb;
};

static PubSlot pubs[MAX_PUBS];
static SubSlot subs[MAX_SUBS];
static int nPubs = 0, nSubs = 0;

enum State { WAITING, AVAILABLE, CONNECTED, LOST };
static State state = WAITING;
static const char* nodeName = "esp32_node";
static unsigned long lastTry = 0, lastPing = 0;

static rcl_allocator_t allocator;
static rclc_support_t support;
static rcl_node_t node;
static rclc_executor_t executor;
static bool supportUp = false, nodeUp = false, execUp = false;

// ---------------------------------------------------------------------------
static const rosidl_message_type_support_t* typeSupport(Kind k) {
  switch (k) {
    case K_INT:   return ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32);
    case K_FLOAT: return ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Float32);
    case K_BOOL:  return ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Bool);
    default:      return ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, String);
  }
}

static void subTramp(const void* m, void* ctx) {
  SubSlot* s = (SubSlot*)ctx;
  if (!s->cb) return;
  switch (s->kind) {
    case K_INT:
      ((void (*)(int32_t))s->cb)(((const std_msgs__msg__Int32*)m)->data);
      break;
    case K_FLOAT:
      ((void (*)(float))s->cb)(((const std_msgs__msg__Float32*)m)->data);
      break;
    case K_BOOL:
      ((void (*)(bool))s->cb)(((const std_msgs__msg__Bool*)m)->data);
      break;
    default: break;
  }
}

// ---- init ------------------------------------------------------------------
void ros_begin_serial(const char* node_name) {
  nodeName = node_name;
  set_microros_transports();
}

void ros_begin_wifi(const char* node_name, const char* ssid, const char* pass,
                    const char* agent_ip, uint16_t port) {
  nodeName = node_name;
  set_microros_wifi_transports((char*)ssid, (char*)pass, (char*)agent_ip, port);
}

// ---- daftar topic ----------------------------------------------------------
static bool addPub(const char* topic, Kind k) {
  if (nPubs >= MAX_PUBS) return false;
  PubSlot& p = pubs[nPubs++];
  p.topic = topic;
  p.kind = k;
  p.h = rcl_get_zero_initialized_publisher();
  p.up = false;
  return true;
}

static bool addSub(const char* topic, Kind k, void* cb) {
  if (nSubs >= MAX_SUBS) return false;
  SubSlot& s = subs[nSubs++];
  memset(&s, 0, sizeof(s));
  s.topic = topic;
  s.kind = k;
  s.h = rcl_get_zero_initialized_subscription();
  s.cb = cb;
  return true;
}

bool ros_add_pub_int(const char* t)    { return addPub(t, K_INT); }
bool ros_add_pub_float(const char* t)  { return addPub(t, K_FLOAT); }
bool ros_add_pub_bool(const char* t)   { return addPub(t, K_BOOL); }
bool ros_add_pub_string(const char* t) { return addPub(t, K_STR); }

bool ros_add_sub_int(const char* t, void (*cb)(int32_t)) { return addSub(t, K_INT, (void*)cb); }
bool ros_add_sub_float(const char* t, void (*cb)(float)) { return addSub(t, K_FLOAT, (void*)cb); }
bool ros_add_sub_bool(const char* t, void (*cb)(bool))   { return addSub(t, K_BOOL, (void*)cb); }

// ---- connect / disconnect --------------------------------------------------
static bool createAll() {
  allocator = rcl_get_default_allocator();
  if (rclc_support_init(&support, 0, NULL, &allocator) != RCL_RET_OK) return false;
  supportUp = true;
  if (rclc_node_init_default(&node, nodeName, "", &support) != RCL_RET_OK) return false;
  nodeUp = true;
  if (rclc_executor_init(&executor, &support.context, nSubs ? nSubs : 1, &allocator) != RCL_RET_OK)
    return false;
  execUp = true;

  for (int i = 0; i < nPubs; i++) {
    if (rclc_publisher_init_best_effort(&pubs[i].h, &node, typeSupport(pubs[i].kind),
                                        pubs[i].topic) != RCL_RET_OK) return false;
    pubs[i].up = true;
  }
  for (int i = 0; i < nSubs; i++) {
    SubSlot& s = subs[i];
    if (rclc_subscription_init_best_effort(&s.h, &node, typeSupport(s.kind), s.topic) != RCL_RET_OK)
      return false;
    s.up = true;
    void* msg = (s.kind == K_INT) ? (void*)&s.mi : (s.kind == K_FLOAT) ? (void*)&s.mf : (void*)&s.mb;
    if (rclc_executor_add_subscription_with_context(&executor, &s.h, msg, subTramp, &s,
                                                    ON_NEW_DATA) != RCL_RET_OK) return false;
  }
  return true;
}

static void destroyAll() {
  if (supportUp) {
    rmw_context_t* ctx = rcl_context_get_rmw_context(&support.context);
    (void)rmw_uros_set_context_entity_destroy_session_timeout(ctx, 0);
  }
  for (int i = 0; i < nPubs; i++)
    if (pubs[i].up) { rcl_publisher_fini(&pubs[i].h, &node); pubs[i].up = false; }
  for (int i = 0; i < nSubs; i++)
    if (subs[i].up) { rcl_subscription_fini(&subs[i].h, &node); subs[i].up = false; }
  if (execUp)    { rclc_executor_fini(&executor); execUp = false; }
  if (nodeUp)    { rcl_node_fini(&node); nodeUp = false; }
  if (supportUp) { rclc_support_fini(&support); supportUp = false; }
}

void ros_spin() {
  switch (state) {
    case WAITING:
      if (millis() - lastTry < 500) break;
      lastTry = millis();
      if (rmw_uros_ping_agent(100, 1) == RMW_RET_OK) state = AVAILABLE;
      break;

    case AVAILABLE:
      if (createAll()) { state = CONNECTED; lastPing = millis(); }
      else { destroyAll(); state = WAITING; }
      break;

    case CONNECTED:
      if (millis() - lastPing > 500) {
        lastPing = millis();
        if (rmw_uros_ping_agent(100, 3) != RMW_RET_OK) { state = LOST; break; }
      }
      if (nSubs > 0) rclc_executor_spin_some(&executor, RCL_MS_TO_NS(10));
      break;

    case LOST:
      destroyAll();
      state = WAITING;
      break;
  }
}

bool ros_connected() { return state == CONNECTED; }

// ---- publish ---------------------------------------------------------------
static PubSlot* findPub(const char* topic, Kind k) {
  if (state != CONNECTED) return NULL;
  for (int i = 0; i < nPubs; i++)
    if (pubs[i].up && pubs[i].kind == k && strcmp(pubs[i].topic, topic) == 0) return &pubs[i];
  return NULL;
}

bool ros_publish_int(const char* topic, int32_t v) {
  PubSlot* p = findPub(topic, K_INT);
  if (!p) return false;
  std_msgs__msg__Int32 m; m.data = v;
  return rcl_publish(&p->h, &m, NULL) == RCL_RET_OK;
}

bool ros_publish_float(const char* topic, float v) {
  PubSlot* p = findPub(topic, K_FLOAT);
  if (!p) return false;
  std_msgs__msg__Float32 m; m.data = v;
  return rcl_publish(&p->h, &m, NULL) == RCL_RET_OK;
}

bool ros_publish_bool(const char* topic, bool v) {
  PubSlot* p = findPub(topic, K_BOOL);
  if (!p) return false;
  std_msgs__msg__Bool m; m.data = v;
  return rcl_publish(&p->h, &m, NULL) == RCL_RET_OK;
}

bool ros_publish_string(const char* topic, const char* s) {
  PubSlot* p = findPub(topic, K_STR);
  if (!p) return false;
  std_msgs__msg__String m;
  m.data.data = (char*)s;
  m.data.size = strlen(s);
  m.data.capacity = m.data.size + 1;
  return rcl_publish(&p->h, &m, NULL) == RCL_RET_OK;
}
