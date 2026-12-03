#pragma once
#include <Arduino.h>
#include <stdint.h>

// ---- init (panggil di setup) ----------------------------------------------
void ros_begin_serial(const char* node_name);
void ros_begin_wifi(const char* node_name, const char* ssid, const char* pass,
                    const char* agent_ip, uint16_t port = 8888);

// ---- daftar topic (panggil di setup, sebelum loop) -------------------------
bool ros_add_pub_int(const char* topic);      // std_msgs/Int32
bool ros_add_pub_float(const char* topic);    // std_msgs/Float32
bool ros_add_pub_bool(const char* topic);     // std_msgs/Bool
bool ros_add_pub_string(const char* topic);   // std_msgs/String

bool ros_add_sub_int(const char* topic, void (*cb)(int32_t));
bool ros_add_sub_float(const char* topic, void (*cb)(float));
bool ros_add_sub_bool(const char* topic, void (*cb)(bool));

// ---- loop ------------------------------------------------------------------
void ros_spin();                // panggil terus di loop(), auto-reconnect
bool ros_connected();

bool ros_publish_int(const char* topic, int32_t v);
bool ros_publish_float(const char* topic, float v);
bool ros_publish_bool(const char* topic, bool v);
bool ros_publish_string(const char* topic, const char* s);
