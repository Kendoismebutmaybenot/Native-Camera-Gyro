// SPDX-License-Identifier: GPL-3.0-only
#include "axis_tap.hpp"
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

namespace ncg::camera_axes {
namespace {
constexpr DWORD timestamp=0x6b0dcf48;
constexpr DWORD image_size=0x6bbf000;
constexpr uintptr_t y_rva=0x3326ab5,x_rva=0x3326abf;
constexpr uintptr_t fpp_y_rva=0x2542dff,fpp_x_rva=0x2542e09;
constexpr uintptr_t fpp_caller_ret=0x36bd750,device_caller_ret=0x23918eb;
constexpr uint8_t fpp_call[]={0xe8,0x70,0x52,0xe8,0xfe};
constexpr uint8_t device_call[]={0xe8,0xd5,0x10,0x1b,0x00};
struct Site {uintptr_t rva;bool y,fpp;};
constexpr std::array<Site,4> sites{{
    {y_rva,true,false},{x_rva,false,false},{fpp_y_rva,true,true},{fpp_x_rva,false,true}
}};
constexpr std::array<uintptr_t,2> code_pages{0x3326000,0x2542000};
constexpr size_t page=4096;
constexpr uint8_t prologue[]={0x48,0x8b,0xc4,0x55,0x53,0x41,0x56,0x48,0x8d,0xa8,0x48,0xff,0xff,0xff,0x48,0x81,0xec,0xa0,0x01,0x00,0x00};
constexpr uint8_t hash_y[]={0x49,0xb8,0x35,0x83,0x87,0xa2,0x89,0x07,0x36,0x88,0x4c,0x39,0x01,0x0f,0x84,0x37,0x02,0x00,0x00};
constexpr uint8_t hash_x[]={0x48,0xb9,0x82,0x81,0x87,0xa2,0x89,0x06,0x36,0x88,0x66,0x0f,0x1f,0x44,0x00,0x00,0x48,0x39,0x08,0x0f,0x84,0x16,0x02,0x00,0x00};
constexpr uint8_t loads[]={
    // Mouse axes (not modified).
    0xf3,0x0f,0x10,0x70,0x0c,0xe9,0x01,0xfd,0xff,0xff,
    0xf3,0x0f,0x10,0x70,0x0c,0xe9,0x65,0xfd,0xff,0xff,
    // CameraY, CameraX. Retain their original continuation branches.
    0xf3,0x0f,0x10,0x49,0x0c,0xe9,0xd1,0xfd,0xff,0xff,
    0xf3,0x0f,0x10,0x40,0x0c,0xe9,0xed,0xfd,0xff,0xff
};
constexpr uint8_t stack_writes[]={0xf3,0x0f,0x11,0x44,0x24,0x30,0x33,0xdb,0xf3,0x0f,0x11,0x4c,0x24,0x34};
// The second reader is the native CameraControl on-foot locomotion input
// path. Its separate device-camera caller is excluded by gameplay gating.
// Global CName registration, both action lookups, local yaw/pitch stores,
// and the untouched mouse branches are verified for this exact PE profile.
constexpr uint8_t fpp_prologue[]={0x4c,0x89,0x4c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18,0x55,0x56,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0x98,0x48,0x81,0xec,0x68,0x01,0x00,0x00};
constexpr uint8_t fpp_hash_y[]={0x4c,0x8b,0x05,0xfe,0xad,0xd1,0x02,0x66,0x0f,0x1f,0x44,0x00,0x00,0x4c,0x39,0x01,0x0f,0x84,0x06,0x02,0x00,0x00};
constexpr uint8_t fpp_hash_x[]={0x48,0x8b,0x0d,0xce,0xad,0xd1,0x02,0x48,0x39,0x08,0x0f,0x84,0xee,0x01,0x00,0x00};
constexpr uint8_t fpp_stack_writes[]={0xf3,0x41,0x0f,0x59,0x47,0x10,0xf3,0x0f,0x11,0x44,0x24,0x30,0xf3,0x41,0x0f,0x59,0x4f,0x14,0xf3,0x0f,0x11,0x4c,0x24,0x34};
constexpr uint8_t fpp_loads[]={
    // Mouse reads not modified.
    0xf3,0x45,0x0f,0x10,0x67,0x0c,0xf3,0x44,0x0f,0x59,0x61,0x0c,0xf3,0x45,0x0f,0x59,0x67,0x1c,0xe9,0x85,0xfd,0xff,0xff,
    0xf3,0x0f,0x10,0x78,0x0c,0xe9,0x98,0xfd,0xff,0xff,
    // CameraY, CameraX.
    0xf3,0x0f,0x10,0x49,0x0c,0xe9,0x02,0xfe,0xff,0xff,
    0xf3,0x0f,0x10,0x40,0x0c,0xe9,0x15,0xfe,0xff,0xff
};
uint8_t* relay=nullptr;
volatile LONG* mask=nullptr;
uint8_t* patched_base=nullptr;
std::array<std::array<uint8_t,5>,sites.size()> installed{};
struct alignas(64) AxisCounters {
    volatile LONG64 total,matched,nonzero,masked_nonzero;
    volatile LONG last_before,last_after;
};
struct alignas(64) RelayData {
    alignas(16) volatile LONG filter[4];
    alignas(64) AxisCounters x,y,fpp_x,fpp_y;
};
RelayData* relay_data=nullptr;
constexpr size_t stub_stride=256;
static_assert(sizeof(RelayData)<=page);

bool displacement(const uint8_t* next,const uint8_t* dst,int32_t& out) {
    const auto d=int64_t(reinterpret_cast<uintptr_t>(dst))-int64_t(reinterpret_cast<uintptr_t>(next));
    if(d<(std::numeric_limits<int32_t>::min)() || d>(std::numeric_limits<int32_t>::max)())return false;
    out=static_cast<int32_t>(d);return true;
}
bool jump(uint8_t* into,const uint8_t* from,const uint8_t* dst) {
    int32_t rel=0;if(!displacement(from+5,dst,rel))return false;
    into[0]=0xe9;std::memcpy(into+1,&rel,4);return true;
}
bool stub(uint8_t* at,const uint8_t* original,const RelayData* data,bool y,bool fpp,const uint8_t* resume,
          const uint8_t* allowed_return=nullptr) {
    auto* axis=fpp?(y?&data->fpp_y:&data->fpp_x):(y?&data->y:&data->x);
    auto* p=at;
    auto emit=[&](std::initializer_list<uint8_t> bytes) {
        for(auto b:bytes)*p++=b;
    };
    auto rip=[&](std::initializer_list<uint8_t> prefix,const volatile void* target) {
        emit(prefix);
        int32_t rel=0;
        if(!displacement(p+4,reinterpret_cast<const uint8_t*>(const_cast<const void*>(target)),rel))return false;
        std::memcpy(p,&rel,4);p+=4;return true;
    };
    std::memcpy(p,original,5);p+=5; // MOVSS mem->xmm clears upper lanes.
    // Only for diagnostics: preserve arithmetic flags and the sole temporary
    // register; no function calls, DLL pointers, or other register writes.
    emit({0x9c,0x41,0x53}); // pushfq; push r11
    if(fpp)emit({0x41,0x52}); // push r10: only used for the exact caller check
    if(!rip({0xf0,0x48,0xff,0x05},&axis->total))return false; // LOCK INC qword
    if(!rip({0xf3,0x0f,0x11,uint8_t(y?0x0d:0x05)},&axis->last_before))return false;
    emit({0x66,0x41,0x0f,0x7e,uint8_t(y?0xcb:0xc3)}); // movd r11d,xmm
    uint8_t* caller_branch=nullptr;
    if(fpp) {
        if(!allowed_return)return false;
        // 0x25429C0 pushes six registers (48 bytes); lea rbp,[rsp-0x68].
        // Native frame RBP remains unchanged here. [rbp+0x98] is therefore
        // the original return address. Mask ONLY CameraControl's callsite,
        // never the device-camera caller even with an erroneously open gate.
        emit({0x49,0xba}); // mov r10, imm64
        const auto addr=reinterpret_cast<uint64_t>(allowed_return);
        std::memcpy(p,&addr,8);p+=8;
        emit({0x4c,0x39,0x95,0x98,0x00,0x00,0x00,0x75}); // cmp [rbp+0x98],r10; jne
        caller_branch=p++;
    }
    if(!rip({0xf0,0x48,0xff,0x05},&axis->matched))return false;
    if(!rip({0x0f,0x54,uint8_t(y?0x0d:0x05)},data->filter))return false; // original ANDPS
    if(caller_branch) {
        if(p-caller_branch-1>127)return false;
        *caller_branch=static_cast<uint8_t>(p-caller_branch-1);
    }
    if(!rip({0xf3,0x0f,0x11,uint8_t(y?0x0d:0x05)},&axis->last_after))return false;
    emit({0x41,0xf7,0xc3,0xff,0xff,0xff,0x7f,0x74}); // test abs(raw bits); jz
    uint8_t* zero_branch=p++;
    if(!rip({0xf0,0x48,0xff,0x05},&axis->nonzero))return false;
    emit({0x66,0x41,0x0f,0x7e,uint8_t(y?0xcb:0xc3)});
    emit({0x41,0xf7,0xc3,0xff,0xff,0xff,0x7f,0x75}); // test abs(masked bits); jnz
    uint8_t* pass_branch=p++;
    if(!rip({0xf0,0x48,0xff,0x05},&axis->masked_nonzero))return false;
    if(p-zero_branch-1>127 || p-pass_branch-1>127)return false;
    *zero_branch=static_cast<uint8_t>(p-zero_branch-1);
    *pass_branch=static_cast<uint8_t>(p-pass_branch-1);
    if(fpp)emit({0x41,0x5a}); // pop r10
    emit({0x41,0x5b,0x9d}); // pop r11; popfq
    return size_t(p-at)+5<=stub_stride && jump(p,p,resume);
}
bool matched(const uint8_t* image) {
    if(!image)return false;
    const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0 ||
       dos->e_lfanew>0x400)return false;
    const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
       nt->FileHeader.TimeDateStamp!=timestamp || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt->OptionalHeader.SizeOfImage!=image_size)return false;
    auto eq=[&](uintptr_t rva,const auto& bytes) {
        return std::memcmp(image+rva,bytes,sizeof bytes)==0;
    };
    return eq(0x33266d0,prologue) && eq(0x332686b,hash_y) &&
           eq(0x3326890,hash_x) && eq(0x3326aa1,loads) &&
           eq(0x33268bd,stack_writes) &&
           eq(0x25429c0,fpp_prologue) && eq(0x2542be3,fpp_hash_y) &&
           eq(0x2542c0b,fpp_hash_x) && eq(0x2542dde,fpp_loads) &&
           eq(0x2542c28,fpp_stack_writes) &&
           eq(fpp_caller_ret-5,fpp_call) && eq(device_caller_ret-5,device_call);
}
uint8_t* allocate_near(uint8_t* address) {
    SYSTEM_INFO si{};GetSystemInfo(&si);
    const uintptr_t gran=si.dwAllocationGranularity;
    const uintptr_t center=reinterpret_cast<uintptr_t>(address)&~(gran-1);
    // Search within rel32 reach; both stubs and all resume jumps fit.
    for(uintptr_t delta=gran;delta<0x70000000;delta+=gran) {
        for(int sign : {1,-1}) {
            if(sign<0 && delta>center)continue;
            const uintptr_t candidate=sign>0?center+delta:center-delta;
            auto out=static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(candidate),2*page,
                MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
            if(out)return out;
        }
    }
    return nullptr;
}
}
static bool install_image(uint8_t* image) noexcept {
    if(patched_base) { set_suppressed(false); return true; }
    if(!matched(image))return false;
    auto allocated=allocate_near(image+y_rva);
    if(!allocated)return false;
    auto* data=reinterpret_cast<RelayData*>(allocated+page);
    auto filter=data->filter;
    for(auto& v:data->filter)v=-1;
    std::array<std::array<uint8_t,5>,sites.size()> jumps{},originals{};
    bool built=true;
    for(size_t i=0;i<sites.size();++i) {
        const auto site=sites[i];
        auto* at=image+site.rva;
        auto* stub_at=allocated+i*stub_stride;
        std::memcpy(originals[i].data(),at,5);
        built=built&&stub(stub_at,at,data,site.y,site.fpp,at+5,image+fpp_caller_ret) &&
              jump(jumps[i].data(),at,stub_at);
    }
    DWORD old=0;
    if(!built || !VirtualProtect(allocated,page,PAGE_EXECUTE_READ,&old)) {
        VirtualFree(allocated,0,MEM_RELEASE);return false;
    }
    FlushInstructionCache(GetCurrentProcess(),allocated,page);
    // Preflight both code pages before writing any site. If either is
    // unavailable, restore protections already changed and leave both intact.
    if(!matched(image)){VirtualFree(allocated,0,MEM_RELEASE);return false;}
    std::array<DWORD,code_pages.size()> protections{};
    size_t writable=0;
    DWORD ignored=0;
    for(auto rva:code_pages) {
        if(!VirtualProtect(image+rva,page,PAGE_EXECUTE_READWRITE,&protections[writable])) {
            for(size_t j=0;j<writable;++j)VirtualProtect(image+code_pages[j],page,protections[j],&ignored);
            VirtualFree(allocated,0,MEM_RELEASE);return false;
        }
        ++writable;
    }
    for(size_t i=0;i<sites.size();++i)std::memcpy(image+sites[i].rva,jumps[i].data(),5);
    for(auto rva:code_pages)FlushInstructionCache(GetCurrentProcess(),image+rva,page);
    bool protected_all=true;
    for(size_t i=0;i<code_pages.size();++i)
        if(!VirtualProtect(image+code_pages[i],page,protections[i],&ignored))protected_all=false;
    if(!protected_all) {
        // Rollback on every writable page. If a protection change fails,
        // never write over an inaccessible page; retained relay remains
        // pass-through for the life of the process.
        for(size_t i=0;i<code_pages.size();++i) {
            const auto rva=code_pages[i];
            if(!VirtualProtect(image+rva,page,PAGE_EXECUTE_READWRITE,&ignored))continue;
            for(size_t j=0;j<sites.size();++j)
                if((sites[j].rva&~uintptr_t(page-1))==rva)
                    std::memcpy(image+sites[j].rva,originals[j].data(),5);
            FlushInstructionCache(GetCurrentProcess(),image+rva,page);
            VirtualProtect(image+rva,page,protections[i],&ignored);
        }
        return false;
    }
    installed=jumps;
    relay=allocated; relay_data=data; mask=filter; patched_base=image;
    return true;
}
bool install() noexcept {
    return install_image(reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)));
}
bool available() noexcept {
    if(!patched_base || !mask)return false;
    // Another later game patch or mod must never leave our other axis active.
    // Do not restore over its code; the detached relay stays in pass-through.
    for(size_t i=0;i<sites.size();++i) {
        if(std::memcmp(patched_base+sites[i].rva,installed[i].data(),5)!=0) {
            InterlockedExchange(mask,-1);return false;
        }
    }
    return true;
}
void set_suppressed(bool enable) noexcept {
    if(mask)InterlockedExchange(mask,(enable&&available())?0:-1);
}
Diagnostics diagnostics() noexcept {
    if(!relay_data)return {};
    const auto read=[](AxisCounters& c) {
        AxisDiagnostics out{};
        out.total=static_cast<uint64_t>(InterlockedCompareExchange64(&c.total,0,0));
        out.matched=static_cast<uint64_t>(InterlockedCompareExchange64(&c.matched,0,0));
        out.nonzero=static_cast<uint64_t>(InterlockedCompareExchange64(&c.nonzero,0,0));
        out.masked_nonzero=static_cast<uint64_t>(InterlockedCompareExchange64(&c.masked_nonzero,0,0));
        const LONG before=InterlockedCompareExchange(&c.last_before,0,0);
        const LONG after=InterlockedCompareExchange(&c.last_after,0,0);
        std::memcpy(&out.last_before,&before,4);std::memcpy(&out.last_after,&after,4);
        return out;
    };
    return {read(relay_data->x),read(relay_data->y),read(relay_data->fpp_x),read(relay_data->fpp_y),InterlockedCompareExchange(mask,0,0)==0};
}
void close() noexcept { set_suppressed(false); }
} // namespace ncg::camera_axes
