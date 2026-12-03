// Test di PC/WSL:
//   ros2 topic echo /counter
//   ros2 topic echo /suhu
//   ros2 topic pub --once /led std_msgs/msg/Bool "{data: true}"
#include <MicroRosHelper.h>

void onLed(bool on)       { digitalWrite(LED_BUILTIN, on); }
void onSpeed(int32_t v)   { /* pakai v di sini */ }

int counter = 0;
unsigned long t0 = 0;

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);

  ros_begin_wifi("esp32_node", "SSID", "PASSWORD", "192.168.x.x");  // atau ros_begin_serial("esp32_node");

  ros_add_pub_int("counter");
  ros_add_pub_float("suhu");
  ros_add_pub_string("status");
  ros_add_sub_bool("led", onLed);
  ros_add_sub_int("speed", onSpeed);
}

void loop() {
  ros_spin();

  if (ros_connected() && millis() - t0 > 100) {
    t0 = millis();
    ros_publish_int("counter", counter++);
    ros_publish_float("suhu", 27.5f);
    ros_publish_string("status", "ok");
  }
}
