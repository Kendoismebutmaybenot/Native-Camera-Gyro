// SPDX-License-Identifier: GPL-3.0-or-later
// Build this test instead of sensor.cpp (it includes the real implementation).
// Run without arguments for deterministic validation. --physical opts into a
// brief shared, read-only real-device smoke test; no controller data is saved.
#include "../plugin/sensor.cpp"
#include <cassert>
#include <atomic>
#include <cstdio>
#include <cstring>
static std::atomic<bool> active{false};
static std::atomic<unsigned> attaches{0}, samples{0}, detaches{0}, bt_samples{0}, valid_feature{0};
extern "C" bool ncg_enabled() { return active; }
extern "C" void ncg_attach(unsigned long long id, const unsigned char* cal, size_t n) {
    assert(id); assert(cal);
    assert(!n || (n >= 35 && cal[0] == 5)); 
    if (n >= 35) ++valid_feature;
    ++attaches;
}
extern "C" void ncg_report(unsigned long long id,const unsigned char* data,size_t n,bool bt) {
    assert(id); assert(full_report(data,n,bt)); ++samples;
    if (bt) ++bt_samples;
}
extern "C" void ncg_detach(unsigned long long id) { assert(id); ++detaches; }
int main(int argc, char* argv[]) {
    unsigned char data[78]{};
    unsigned count=0;
    for (int bt=0;bt<2;++bt) for(unsigned id=0;id<256;++id) for(unsigned size=0;size<=78;++size) {
        data[0]=static_cast<unsigned char>(id);
        assert(full_report(data,size,bt) == ((!bt && id==1 && size==64) || (bt && id==0x31 && size==78)));
        ++count;
    }
    assert(sony_path(L"\\\\?\\HID#VID_054C&PID_0CE6"));
    assert(sony_path(L"\\\\?\\hid#..._vid&0002054c_pid&0df2"));
    assert(!sony_path(L"\\\\?\\hid#vid_045e&pid_028e"));
    for(unsigned i=0;i<40;++i){sensor_stop();sensor_start();sensor_start();Sleep(5);sensor_stop();}
    assert(attaches==0 && samples==0 && detaches==0);
    std::printf("%u report ID/size/transport combinations; 40 disabled lifecycle checks passed.\n",count);
    if (argc==2 && std::strcmp(argv[1],"--physical")==0) {
        active=true; sensor_start(); Sleep(1100); active=false; Sleep(100); sensor_stop();
        assert(attaches==detaches);
        std::printf("Physical streams=%u, samples=%u (USB=%u, BT=%u), detached=%u, calibration feature reads=%u\n",
                    attaches.load(),samples.load(),samples.load()-bt_samples.load(),bt_samples.load(),detaches.load(),valid_feature.load());
        if (!samples) std::puts("No physical sensor reports observed; hardware test not verified.");
    }
}

