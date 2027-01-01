// Optional, shared USB/Bluetooth read only. Run with a real, stationary DualSense/Edge.
#include <chrono>
#include <thread>
#include <cstdio>
#include "sensor.hpp"
extern "C" void ncg_config(const char*,size_t);
extern "C" void ncg_calibrate();
extern "C" unsigned char ncg_status();
extern "C" void ncg_close();
int main(){
 const char c[]="[controller]\ngyro_activation=always";
 ncg_config(c,sizeof(c)-1);sensor_start();
 std::this_thread::sleep_for(std::chrono::milliseconds(1300));ncg_calibrate();
 std::this_thread::sleep_for(std::chrono::milliseconds(1700));
 auto state=ncg_status();sensor_stop();ncg_close();
 std::printf("Physical sensor-to-Tequila-calibration status %u (2=success; 5=device moved)\n",unsigned(state));
 return state==2?0:1;
}