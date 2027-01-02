// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "xeno_dot_model.h"
#include <optional>
#include <windows.h>
#include <type_traits>
#include <nxrecomp/ctx.h>

namespace xeno_dot {
struct WindowsReader {
    template<class T> std::optional<T> Read(std::uint64_t address)const{
        static_assert(std::is_trivially_copyable_v<T>);
        if(address<0x2000000000ULL||address>0x8000000000ULL-sizeof(T))return {};
        MEMORY_BASIC_INFORMATION region{};
        if(!VirtualQuery(reinterpret_cast<void*>(address),&region,sizeof(region))||region.State!=MEM_COMMIT||
           (region.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return {};
        const auto base=reinterpret_cast<std::uint64_t>(region.BaseAddress);
        if(address-base>region.RegionSize||region.RegionSize-(address-base)<sizeof(T))return {};
        T value{};SIZE_T bytes{};
        if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),&value,sizeof(T),&bytes)||bytes!=sizeof(T))return {};
        return value;
    }
};
constexpr std::uint64_t EnemyVtable=0x7100baf320ULL, EnemyWrapperVtable=0x7100bb0a50ULL, EnemyHpBlock=0x149c;
template<class Reader> std::optional<std::uint64_t> Module(const Reader& reader,std::uint64_t world,std::uint64_t slot){
    if(!world)return {};
    const auto tables=reader.template Read<std::uint64_t>(world+0x1130);
    const auto indexAddress=reader.template Read<std::uint64_t>(slot);
    if(!tables||!*tables||!indexAddress||!*indexAddress)return {};
    const auto index=reader.template Read<std::int32_t>(*indexAddress);
    if(!index||*index<0||*index>1024)return {};
    return reader.template Read<std::uint64_t>(*tables+8ULL* *index);
}
// Resolution is only a current party-registry observation: 1=zero handle,
// 2=unresolved/read failure, 3=resolved non-party, 4=party candidate.
template<class Reader> void ResolvePilot(const Reader& reader,PilotSample& s){
    s.character=0;s.resolution=s.source?2:1;if(!s.source)return;
    const auto registry=Module(reader,s.world,0x7100bd34c0ULL);
    if(!registry||!*registry)return;
    const auto count=reader.template Read<std::uint32_t>(*registry+0x78);
    const auto mask=reader.template Read<std::uint32_t>(*registry+0x8c);
    const auto entries=reader.template Read<std::uint64_t>(*registry+0x58);
    if(!count||!*count||*count>65536||!mask||!entries||!*entries)return;
    const auto key=s.source&*mask;const auto entry=*entries+16ULL*(key%*count);
    const auto node=reader.template Read<std::uint64_t>(entry);
    const auto stored=reader.template Read<std::uint32_t>(entry+8);
    if(!node||!*node||!stored||*stored!=key)return;
    const auto actorClass=reader.template Read<std::uint32_t>(*node+0x30);
    if(!actorClass)return;
    if(*actorClass!=2){s.resolution=3;return;}
    const auto character=reader.template Read<std::uint16_t>(*node+0xac);
    if(character&&*character){s.character=*character;s.resolution=4;}
}
template<class Reader> void CapturePilotSource(const Reader& reader,PilotSample& s){
    const auto source=reader.template Read<std::uint32_t>(s.effectRecord);
    const auto effect=reader.template Read<std::uint16_t>(s.effectRecord+6);
    if(!source||!effect){s.issues|=PilotRead;return;}
    s.source=*source;s.effect=*effect;ResolvePilot(reader,s);
}
template<class Reader> PilotSample CapturePilot(const Reader& reader,const Ctx& c,PilotAction action,
        unsigned route,std::uint64_t world,std::uint32_t thread,std::uint64_t now){
    PilotSample s{};s.action=action;s.route=route;s.world=world;s.thread=thread;s.time=now;s.frame=c.x[31];
    const auto read32=[&](std::uint64_t address){const auto v=reader.template Read<std::uint32_t>(address);
        if(!v)s.issues|=PilotRead;return v.value_or(0);};
    if(action==PilotAction::producer){
        const auto actor=reader.template Read<std::uint64_t>(c.x[0]);
        const auto hp=reader.template Read<std::uint64_t>(c.x[0]+8);
        const auto node=actor?reader.template Read<std::uint64_t>(*actor+0x38):std::optional<std::uint64_t>{};
        if(!actor||!hp||!node||!*node){s.issues|=PilotRead;return s;}
        s.actor=*hp;s.target=read32(*node+0x34);
        s.effectRecord=c.x[1];CapturePilotSource(reader,s);
        const auto vtable=reader.template Read<std::uint64_t>(s.actor);
        if(!vtable||*vtable!=EnemyVtable)s.issues|=PilotRead;
    }else if(action==PilotAction::producerEnd){s.frame+=route==1?0x1a0:0x180;
    }else if(action==PilotAction::enqueue){
        if(c.x[29]!=s.frame+8){s.issues|=PilotFrame;return s;}
        const auto caller=reader.template Read<std::uint64_t>(c.x[29]+8);
        if(!caller){s.issues|=PilotRead;return s;}
        if(*caller==0x71004d2b24ULL)s.route=1;
        else if(*caller==0x71004d3004ULL)s.route=2;
        else{s.action=PilotAction::none;return s;}
        s.task=c.x[0];s.message=c.x[21];
        if(s.message!=s.frame+0x80)s.issues|=PilotFrame;
        s.frame+=0x40+(s.route==1?0x1a0:0x180);
        if(read32(s.message+8)!=0x11||read32(s.task+0x38)!=0x11)s.issues|=PilotCopy;
        s.target=read32(s.message+0x10);s.amount=std::int32_t(read32(s.message+0x14));
        if(s.target!=read32(s.task+0x40)||s.amount!=std::int32_t(read32(s.task+0x44)))s.issues|=PilotCopy;
    }else if(action==PilotAction::delivery||action==PilotAction::deliveryEnd){
        s.task=c.x[19];
        if(c.x[29]!=s.frame+0x10)s.issues|=PilotFrame;
        if(action==PilotAction::delivery){
            s.message=c.x[1];
            if(s.message!=s.task+0x30)s.issues|=PilotPointer;
            if(read32(s.task+0x38)!=0x11){s.action=PilotAction::none;return s;}
            s.target=read32(s.task+0x40);s.amount=std::int32_t(read32(s.task+0x44));
        }
    }else if(action==PilotAction::receiver){
        s.message=c.x[1];s.target=read32(s.message);s.amount=std::int32_t(read32(s.message+4));
    }else if(action==PilotAction::retire)s.task=c.x[0];
    return s;
}
template<class Reader> ApplySample CaptureApply(const Reader& reader,const Ctx& c,std::uint32_t thread,std::uint64_t now){
    ApplySample s{};s.actor=c.x[22];s.frame=c.x[31];s.thread=thread;s.time=now;
    if(c.x[29]!=s.frame+0x50){s.tick=true;s.issues|=PilotFrame;return s;}
    const auto caller=reader.template Read<std::uint64_t>(c.x[29]+8);
    if(!caller){s.tick=true;s.issues|=PilotRead;return s;}
    if(*caller!=0x710043f928ULL)return s;
    s.tick=true;s.target=std::uint32_t(c.x[19]);s.amount=std::int32_t(c.x[25]);
    if(c.x[24]!=1||c.x[20]!=0||!s.target)s.issues|=PilotCopy;
    const auto vtable=reader.template Read<std::uint64_t>(s.actor);
    s.supported=vtable&&*vtable==EnemyVtable;
    if(!s.supported){s.issues|=PilotRead;return s;}
    const auto hp=reader.template Read<std::uint32_t>(s.actor+EnemyHpBlock+8);
    const auto cap=reader.template Read<std::uint32_t>(s.actor+EnemyHpBlock+0xe8);
    if(!hp||!cap||!*cap||*cap>INT32_MAX||*hp>*cap){s.issues|=PilotRead;return s;}
    s.hp=*hp;s.cap=*cap;s.hpPresent=true;return s;
}
struct LifeSample {std::uint64_t actor{},frame{},time{};std::uint32_t thread{},issues{};};
template<class Reader> LifeSample CaptureLife(const Reader& reader,const Ctx& c,Life action,std::uint32_t thread,std::uint64_t now){
    LifeSample s{};s.frame=c.x[31];s.thread=thread;s.time=now;
    if(action==Life::construct){s.actor=c.x[0];if(s.actor<0x2000000000ULL||s.actor>=0x8000000000ULL)s.issues|=PilotRead;return s;}
    if(action==Life::destroy){
        s.actor=c.x[0]+0x60;const auto wrapper=reader.template Read<std::uint64_t>(c.x[0]);
        if(!wrapper||*wrapper!=EnemyWrapperVtable)s.issues|=PilotRead;
    }else{s.actor=c.x[19];if(c.x[29]!=s.frame+0x40)s.issues|=PilotFrame;}
    const auto vtable=reader.template Read<std::uint64_t>(s.actor);
    if(!vtable||*vtable!=EnemyVtable)s.issues|=PilotRead;
    return s;
}
}
