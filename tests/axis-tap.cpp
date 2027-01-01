// SPDX-License-Identifier: GPL-3.0-only
// Execute emitted stubs in a private fixture; never load the game executable.
#include "axis_tap.cpp"
#include <iostream>
#include <limits>
using namespace ncg::camera_axes;
using Getter=float(*)(const float*);
static Getter wrapper(uint8_t* block,RelayData* data,bool y,bool fpp,bool correct_caller) {
 const uint8_t load_x[]={0xf3,0x0f,0x10,0x40,0x0c},load_y[]={0xf3,0x0f,0x10,0x49,0x0c};
 auto* p=block;
 auto emit=[&](std::initializer_list<uint8_t> b){for(auto v:b)*p++=v;};
 auto imm64=[&](uint64_t n){std::memcpy(p,&n,8);p+=8;};
 constexpr uint64_t sentinel=0x1122334455667788ull;
 auto allowed=block+496;
 if(!y)emit({0x48,0x8b,0xc1}); // mov rax,rcx
 if(fpp) {
   // Build exactly the native caller-return layout in a private stack frame.
   emit({0x55,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0xec}); // push rbp; sub rsp,b0; mov rbp,rsp
   emit({0x49,0xba});imm64(reinterpret_cast<uint64_t>(correct_caller?allowed:block+504));
   emit({0x4c,0x89,0x95,0x98,0x00,0x00,0x00}); // mov [rbp+0x98],r10
 }
 emit({0x49,0xbb});imm64(sentinel); // r11
 emit({0x49,0xba});imm64(sentinel); // r10
 emit({0xf9}); // stc
 if(!jump(p,p,block+64))return nullptr;
 if(!stub(block+64,y?load_y:load_x,data,y,fpp,block+352,allowed))return nullptr;
 p=block+352;
 if(fpp)emit({0x48,0x8d,0xa5,0xb0,0x00,0x00,0x00,0x5d}); // lea rsp,[rbp+b0]; pop rbp, preserves flags
 if(y)emit({0x0f,0x28,0xc1}); // movaps xmm0,xmm1
 emit({0x73});uint8_t* bad_carry=p++; // jnc
 emit({0x48,0xba});imm64(sentinel);
 emit({0x49,0x39,0xd3,0x75});uint8_t* bad_r11=p++;
 emit({0x49,0x39,0xd2,0x75});uint8_t* bad_r10=p++;
 emit({0xc3});
 for(auto* b : {bad_carry,bad_r11,bad_r10})*b=static_cast<uint8_t>(p-b-1);
 emit({0xb8,0x00,0x00,0x80,0xff,0x66,0x0f,0x6e,0xc0,0xc3}); // return -Inf on corruption
 return reinterpret_cast<Getter>(block);
}
int main(){
 auto bytes=static_cast<uint8_t*>(VirtualAlloc(nullptr,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
 if(!bytes)return 1;
 auto* data=reinterpret_cast<RelayData*>(bytes+4096);
 for(auto& v:data->filter)v=-1;
 // Test both native paths and both accepted/other callers of FPP path.
 auto x=wrapper(bytes,data,false,false,true);
 auto y=wrapper(bytes+512,data,true,false,true);
 auto fx=wrapper(bytes+1024,data,false,true,true);
 auto fy=wrapper(bytes+1536,data,true,true,true);
 auto dx=wrapper(bytes+2048,data,false,true,false);
 auto dy=wrapper(bytes+2560,data,true,true,false);
 if(!x||!y||!fx||!fy||!dx||!dy)return 2;
 DWORD old=0;if(!VirtualProtect(bytes,4096,PAGE_EXECUTE_READ,&old))return 6;
 FlushInstructionCache(GetCurrentProcess(),bytes,4096);
 for(float test : {-.75f,0.f,.9f,1.f}) {
  const float input[]={2,3,4,test};
  InterlockedExchange(data->filter,-1);
  if(x(input)!=test||y(input)!=test||fx(input)!=test||fy(input)!=test)return 7;
  InterlockedExchange(data->filter,0);
  if(x(input)!=0||y(input)!=0||fx(input)!=0||fy(input)!=0||dx(input)!=test||dy(input)!=test||input[3]!=test)return 8;
  InterlockedExchange(data->filter,-1);
  if(x(input)!=test||y(input)!=test||fx(input)!=test||fy(input)!=test)return 9;
 }
 for(auto* c:{&data->x,&data->y})
  if(c->total!=12||c->matched!=12||c->nonzero!=9||c->masked_nonzero!=3)return 24;
 for(auto* c:{&data->fpp_x,&data->fpp_y})
  if(c->total!=16||c->matched!=12||c->nonzero!=12||c->masked_nonzero!=3)return 25;
 float before=0,after=0;LONG v=data->fpp_x.last_before;memcpy(&before,&v,4);
 v=data->fpp_x.last_after;memcpy(&after,&v,4);if(before!=1.f||after!=1.f)return 26;
 // Actual profile rejects this ordinary test process.
 if(install() || available()) return 10;
 // Synthetic PE with exact measured signatures, never an actual game exe.
 auto sim=static_cast<uint8_t*>(VirtualAlloc(nullptr,image_size,MEM_RESERVE,PAGE_NOACCESS));
 if(!sim)return 11;
 for(uintptr_t r : {uintptr_t(0),code_pages[0],code_pages[1],fpp_caller_ret&~uintptr_t(4095),device_caller_ret&~uintptr_t(4095)})
    if(!VirtualAlloc(sim+r,4096,MEM_COMMIT,PAGE_READWRITE))return 12;
 auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(sim);dos->e_magic=IMAGE_DOS_SIGNATURE;dos->e_lfanew=0x80;
 auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(sim+0x80);
 nt->Signature=IMAGE_NT_SIGNATURE;nt->FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;nt->FileHeader.TimeDateStamp=timestamp;
 nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;nt->OptionalHeader.SizeOfImage=image_size;
 memcpy(sim+0x33266d0,prologue,sizeof prologue);memcpy(sim+0x332686b,hash_y,sizeof hash_y);
 memcpy(sim+0x3326890,hash_x,sizeof hash_x);memcpy(sim+0x3326aa1,loads,sizeof loads);
 memcpy(sim+0x33268bd,stack_writes,sizeof stack_writes);
 memcpy(sim+0x25429c0,fpp_prologue,sizeof fpp_prologue);
 memcpy(sim+0x2542be3,fpp_hash_y,sizeof fpp_hash_y);memcpy(sim+0x2542c0b,fpp_hash_x,sizeof fpp_hash_x);
 memcpy(sim+0x2542dde,fpp_loads,sizeof fpp_loads);memcpy(sim+0x2542c28,fpp_stack_writes,sizeof fpp_stack_writes);
 memcpy(sim+fpp_caller_ret-5,fpp_call,sizeof fpp_call);memcpy(sim+device_caller_ret-5,device_call,sizeof device_call);
 // Invalid second path or caller must not patch any part of either page.
 sim[fpp_y_rva]^=1;
 if(install_image(sim)||sim[y_rva]!=0xf3||sim[x_rva]!=0xf3||sim[fpp_x_rva]!=0xf3)return 13;
 sim[fpp_y_rva]^=1;sim[fpp_caller_ret-5]^=1;
 if(install_image(sim)||sim[y_rva]!=0xf3||sim[fpp_y_rva]!=0xf3)return 27;
 sim[fpp_caller_ret-5]^=1;
 std::array<std::array<uint8_t,page>,code_pages.size()> expected{};
 for(size_t i=0;i<code_pages.size();++i) {
     memcpy(expected[i].data(),sim+code_pages[i],page);
     if(!VirtualProtect(sim+code_pages[i],page,PAGE_EXECUTE_READ,&old))return 14;
 }
 if(!install_image(sim)||!available())return 15;
 for(auto site:sites) {
     if(sim[site.rva]!=0xe9)return 16;
     for(size_t i=0;i<code_pages.size();++i)
         if((site.rva&~uintptr_t(page-1))==code_pages[i])
             memcpy(expected[i].data()+site.rva-code_pages[i],sim+site.rva,5);
 }
 for(size_t i=0;i<code_pages.size();++i) {
     if(memcmp(expected[i].data(),sim+code_pages[i],page)!=0)return 17;
     MEMORY_BASIC_INFORMATION mbi{};
     if(!VirtualQuery(sim+code_pages[i],&mbi,sizeof mbi)||mbi.Protect!=PAGE_EXECUTE_READ)return 18;
 }
 set_suppressed(true);if(*mask!=0||!diagnostics().suppressed)return 19;
 close();if(*mask!=-1||diagnostics().suppressed)return 20;
 // Later incompatible modification of ONE secondary site disables all axes.
 if(!VirtualProtect(sim+code_pages[1],page,PAGE_EXECUTE_READWRITE,&old))return 21;
 sim[fpp_y_rva]^=1;
 if(!VirtualProtect(sim+code_pages[1],page,old,&old))return 22;
 set_suppressed(true);if(available()||*mask!=-1)return 23;
 VirtualFree(bytes,0,MEM_RELEASE);
 std::cout<<"Four axis local read relays, exact FPP caller guard, counters and transactional profile rejection passed\n";
}
