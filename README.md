# Arshtnya

A small Arduino library of **plain C-style functions** on top of `micro_ros_arduino`, so using micro-ROS on an ESP32 is just `ros_begin_wifi()`, `ros_publish_int()` and `ros_spin()`. No classes, no templates.

Target setup: **ESP32-S3 · Arduino IDE on Windows · ROS 2 Jazzy (in WSL2)**.

The include header is `MicroRosHelper.h`:

```cpp
#include <MicroRosHelper.h>
```

This README also documents the full setup path from scratch (Windows + WSL2 + Jazzy), including the pitfalls hit on the way.

---

## Contents
1. [Requirements](#1-requirements)
2. [Install micro_ros_arduino (Jazzy)](#2-install-micro_ros_arduino-jazzy)
3. [Fix: missing `esp32s3` precompiled folder](#3-fix-missing-esp32s3-precompiled-folder)
4. [Install this library](#4-install-this-library)
5. [Quick start](#5-quick-start)
6. [API reference](#6-api-reference)
7. [ROS 2 side: WSL2 + Jazzy + micro-ROS agent](#7-ros-2-side-wsl2--jazzy--micro-ros-agent)
8. [Optional: custom messages (`esp32_msgs`)](#8-optional-custom-messages-esp32_msgs)
9. [Running the original `esp32_ros` example](#9-running-the-original-esp32_ros-example)
10. [Troubleshooting](#10-troubleshooting)
11. [Adding more message types](#11-adding-more-message-types)
12. [Credits](#12-credits)

---

## 1. Requirements

- Windows 10/11 with **WSL2** (Ubuntu 24.04 for Jazzy) and **Docker Desktop** (WSL2 backend)
- **Arduino IDE** with the **ESP32** board package
- ROS 2 **Jazzy** installed in WSL
- An ESP32-S3 board
- `micro_ros_arduino` release **`v2.0.8-jazzy`**

## 2. Install micro_ros_arduino (Jazzy)

1. Download the `v2.0.8-jazzy` release of [micro_ros_arduino](https://github.com/micro-ROS/micro_ros_arduino/releases/tag/v2.0.8-jazzy).
2. Install it either way:
   - Arduino IDE: *Sketch → Include Library → Add .ZIP Library…*
   - or extract it to `C:\Users\<you>\Documents\Arduino\libraries\micro_ros_arduino`
   (make sure there is no nested `micro_ros_arduino\micro_ros_arduino\src`).
3. In the Arduino IDE select board **ESP32S3 Dev Module** and the right `COMx` port.

> The library was written against ESP32 Arduino core **2.0.x**. If you get odd compile/link errors with core 3.x, downgrade the ESP32 core in *Boards Manager*.

## 3. Fix: missing `esp32s3` precompiled folder

Symptom:

```
Precompiled library in ".../micro_ros_arduino/src/esp32s3" not found
undefined reference to `rclc_support_init'
undefined reference to `rcl_publish'
...
```

The linker looks for `libmicroros.a` in `src\esp32s3`, but the folder does not exist, so every `rcl*`/`rclc*` function is "undefined". Fix: copy `esp32` to `esp32s3`.

**File Explorer:** open `Documents\Arduino\libraries\micro_ros_arduino\src\`, copy the `esp32` folder, paste it, rename the copy to `esp32s3`.

**CMD:**
```cmd
cd %USERPROFILE%\Documents\Arduino\libraries\micro_ros_arduino\src
xcopy esp32 esp32s3 /E /I
```

**PowerShell:**
```powershell
cd $HOME\Documents\Arduino\libraries\micro_ros_arduino\src
Copy-Item -Recurse .\esp32 .\esp32s3
```

Check that `esp32s3\libmicroros.a` exists, then **restart the Arduino IDE** and compile again.

## 4. Install this library

1. Put the `Arshtnya` folder in `Documents\Arduino\libraries\` (or install the repo ZIP via *Add .ZIP Library…*).
2. Restart the Arduino IDE.
3. Open *File → Examples → Arshtnya → Basic*.

## 5. Quick start

```cpp
#include <MicroRosHelper.h>

void onLed(bool on) { digitalWrite(LED_BUILTIN, on); }

void setup() {
  ros_begin_wifi("esp32_node", "SSID", "PASSWORD", "192.168.x.x");  // or ros_begin_serial("esp32_node")

  ros_add_pub_int("counter");
  ros_add_pub_float("temperature");
  ros_add_sub_bool("led", onLed);
}

void loop() {
  ros_spin();                                   // connects + auto-reconnects to the agent
  if (ros_connected()) {
    ros_publish_int("counter", 123);
    ros_publish_float("temperature", 27.5f);
  }
}
```

Register every topic in `setup()`. After that, `loop()` only needs `ros_spin()` and `ros_publish_*()`.

## 6. API reference

| Function | Description |
|---|---|
| `ros_begin_serial(node)` | Serial transport |
| `ros_begin_wifi(node, ssid, pass, agent_ip, port=8888)` | WiFi UDP transport |
| `ros_add_pub_int / float / bool / string(topic)` | Register a publisher |
| `ros_add_sub_int / float / bool(topic, cb)` | Register a subscriber; `cb(value)` runs on each message |
| `ros_spin()` | Call every `loop()`. Connects to the agent and reconnects automatically |
| `ros_connected()` | `true` when connected to the agent |
| `ros_publish_int / float / bool / string(topic, value)` | Publish; returns `false` if not connected |

Message types: `std_msgs` Int32, Float32, Bool, String (String is publish-only).
Limits: 8 publishers and 8 subscribers (change `MAX_PUBS` / `MAX_SUBS` in `src/MicroRosHelper.cpp`).

## 7. ROS 2 side: WSL2 + Jazzy + micro-ROS agent

### 7.1 Share the USB port with WSL2 (serial transport only)
WSL2 cannot see USB devices by default. Use **usbipd-win**:

```powershell
# PowerShell as Administrator
winget install usbipd
usbipd list                          # find the BUSID of the ESP32-S3
usbipd bind --busid 2-3
usbipd attach --wsl --busid 2-3
```

In WSL check `ls /dev/ttyACM*` (or `/dev/ttyUSB*`).
While attached to WSL the port is **not** available to the Arduino IDE: detach (`usbipd detach --busid 2-3`) before uploading again.

### 7.2 Run the agent (Docker, Jazzy)
Serial:
```bash
docker run -it --rm -v /dev:/dev --privileged --net=host \
  microros/micro-ros-agent:jazzy serial --dev /dev/ttyACM0 -v6
```

WiFi (UDP, matches `ros_begin_wifi`):
```bash
docker run -it --rm --net=host microros/micro-ros-agent:jazzy udp4 --port 8888
```
For WiFi, `agent_ip` in the sketch must be an IP of the PC that the ESP32 can reach, and the Windows firewall must allow UDP 8888. If the agent runs inside WSL2, make sure that traffic is actually forwarded to WSL.

### 7.3 Test
```bash
source /opt/ros/jazzy/setup.bash
ros2 topic echo /counter
ros2 topic pub --once /led std_msgs/msg/Bool "{data: true}"
```

## 8. Optional: custom messages (`esp32_msgs`)

Only needed if you use custom message/service types (for example the `esp32_ros` example). The precompiled library has to be rebuilt with your package. Run in PowerShell (Docker Desktop must be running):

```powershell
cd $HOME\Documents\Arduino\libraries\micro_ros_arduino

# 1. copy your message package
Copy-Item -Recurse C:\path\to\esp32_ros\esp32_msgs .\extras\library_generation\extra_packages\

# 2. edit extras\library_generation\colcon.meta and raise the max number of services to 6

# 3. build the library (use ${PWD}, not $(pwd), in PowerShell)
docker run -it --rm -v ${PWD}:/project --env MICROROS_LIBRARY_FOLDER=extras `
  microros/micro_ros_static_library_builder:jazzy

# 4. recreate the esp32s3 folder from the freshly built esp32 one
Remove-Item -Recurse -Force .\src\esp32s3 -ErrorAction SilentlyContinue
Copy-Item -Recurse .\src\esp32 .\src\esp32s3
```

Check on Docker Hub that the `micro_ros_static_library_builder:jazzy` tag exists. Always redo step 4 after every rebuild, otherwise `esp32s3` contains the old library.

The same `esp32_msgs` package must also be built in your ROS 2 workspace (see section 9) so `ros2` knows the types.

## 9. Running the original `esp32_ros` example

Repo: <https://github.com/mgonzs13/esp32_ros> (micro-ROS on ESP32-S3: publishes Wi-Fi scan data and exposes an LED service).

1. Install `micro_ros_arduino` (`v2.0.8-jazzy`), fix `esp32s3` (section 3), rebuild with `esp32_msgs` (section 8).
2. In the Arduino IDE install **Adafruit NeoPixel** (*Tools → Manage Libraries*), select **ESP32S3 Dev Module** and the `COMx` port.
3. Open the sketch in the repo's `esp32_node` directory and upload it.
4. Build the messages in WSL:
   ```bash
   cd ~/ros2_ws/src
   git clone https://github.com/mgonzs13/esp32_ros.git
   cd ~/ros2_ws
   colcon build --packages-select esp32_msgs
   source install/setup.bash
   ```
5. Attach the USB port (section 7.1) and start the agent (section 7.2).
6. Verify:
   ```bash
   ros2 topic echo /wifi_scan
   ros2 service call /set_led_color esp32_msgs/srv/SetLedColor "{'color': {'r': 1, 'g': 0, 'b': 1}}"
   ```

## 10. Troubleshooting

| Problem | Fix |
|---|---|
| `Precompiled library in ...\esp32s3 not found`, many `undefined reference to rclc_*` | Section 3: copy `src\esp32` to `src\esp32s3`, restart the IDE |
| Strange compile/link errors with a new ESP32 core | Downgrade ESP32 core to 2.0.x |
| `Copy-Item` is not recognized | You are in CMD; use `xcopy` or open PowerShell |
| `$(pwd)` does not work in Docker command | In PowerShell use `${PWD}` (CMD: `%cd%`) |
| `/dev/ttyACM0` missing in WSL | Section 7.1: `usbipd bind` + `usbipd attach --wsl` |
| Cannot upload from Arduino IDE | The port is attached to WSL; `usbipd detach` first |
| Topics do not appear | Agent not running, wrong port/IP, or `ros_add_*` called after connecting (register in `setup()`) |
| WiFi never connects | Wrong SSID/password, wrong agent IP, firewall blocks UDP 8888 |
| `ros2` does not know the message type | Build and `source` `esp32_msgs` in the workspace |
| Docker pull of `...:jazzy` fails | The tag may not exist; check Docker Hub |

## 11. Adding more message types

In `src/MicroRosHelper.cpp`: add a new `Kind`, include the message header, then extend `typeSupport()`, `subTramp()` and add one `ros_add_*` and one `ros_publish_*` function. For custom messages rebuild the library first (section 8).

## 12. Credits

- [micro-ROS / micro_ros_arduino](https://github.com/micro-ROS/micro_ros_arduino)
- [mgonzs13/esp32_ros](https://github.com/mgonzs13/esp32_ros) for the original ESP32-S3 example and `esp32_msgs`
