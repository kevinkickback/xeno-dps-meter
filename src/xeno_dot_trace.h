// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "xeno_dot_model.h"
#include <windows.h>
#include <filesystem>
#include <string>
#include <string_view>

namespace xeno_dot {
inline const char* Stage(PilotAction a){switch(a){
    case PilotAction::producer:return "producer";case PilotAction::producerEnd:return "producer_end";
    case PilotAction::enqueue:return "enqueue";case PilotAction::delivery:return "delivery";
    case PilotAction::deliveryEnd:return "delivery_end";case PilotAction::receiver:return "receiver";
    case PilotAction::retire:return "retire";case PilotAction::application:return "application";
    case PilotAction::clear:return "clear";default:return "fault";}}
inline const char* ResultName(Result r){switch(r){
    case Result::counted:return "counted";case Result::unvalidated:return "unvalidated";
    case Result::unresolved:return "unresolved";case Result::rejected:return "rejected";
    case Result::noDamage:return "no_damage";case Result::superseded:return "fight_changed";
    case Result::actorLimit:return "actor_limit";default:return "observation";}}
inline std::string Json(const Record& r){
    const auto& e=r.evidence;std::string out="{\"type\":\"dot\"";
    const auto n=[&](const char* k,std::uint64_t v){out+=",\"";out+=k;out+="\":";out+=std::to_string(v);};
    n("record",r.ordinal);n("time_ms",r.time);n("fight",r.session);n("task",e.taskId);n("target_id",e.targetId);
    n("effect_id",e.effect);n("producer_route",e.route);n("candidate_character",e.character);
    n("source_resolution",e.resolution);n("issues",e.issues);n("discarded_tasks",e.discardedTasks);
    out+=",\"stage\":\"";out+=Stage(e.action);out+="\",\"result\":\"";out+=ResultName(r.result);out+='"';
    out+=",\"exact\":";out+=e.exact?"true":"false";
    out+=",\"reported_damage\":"+std::to_string(r.amount);
    out+=",\"hp_before\":"+(r.beforePresent?std::to_string(r.before):"null");
    out+=",\"hp_after\":"+(r.afterPresent?std::to_string(r.after):"null");
    out+=",\"hp_loss\":"+((r.beforePresent&&r.afterPresent&&r.before>=r.after)?std::to_string(r.before-r.after):"null");
    out+="}\n";return out;
}
// Only the existing HUD worker uses this sink. Native callbacks never do I/O.
class Trace {
    HANDLE file=INVALID_HANDLE_VALUE;
    std::filesystem::path path;
    std::uint64_t bytes{};
    DWORD error{};
    bool limited{},limitWritten{};
    static constexpr std::uint64_t Limit=4*1024*1024;
    void Write(const std::string& text,bool status=false){
        if(file==INVALID_HANDLE_VALUE||error||(limited&&(!status||limitWritten)))return;
        const auto budget=status?Limit:Limit-2048;
        if(bytes>=budget||text.size()>budget-bytes){limited=true;return;}
        DWORD written{};
        if(!WriteFile(file,text.data(),DWORD(text.size()),&written,nullptr)||written!=text.size())error=GetLastError()?GetLastError():ERROR_WRITE_FAULT;
        else bytes+=written;
    }
public:
    ~Trace(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    void Start(const std::filesystem::path& directory,unsigned target,std::string_view build){
        std::error_code ec;std::filesystem::create_directories(directory,ec);
        if(ec){error=ec.value();return;}
        FILETIME ft{};GetSystemTimeAsFileTime(&ft);
        const auto stamp=(std::uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
        path=directory/("dot-"+std::to_string(stamp)+"-"+std::to_string(GetCurrentProcessId())+".jsonl");
        file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){error=GetLastError();return;}
        Write("{\"type\":\"header\",\"xeno_dot_trace\":1,\"target\":"+std::to_string(target)+
            ",\"maximum_bytes\":"+std::to_string(Limit)+",\"payload_build\":\""+std::string(build)+
            "\",\"all_sources_verified\":false,\"damage_basis\":\"reported\"}\n");
    }
    const std::filesystem::path& Path()const{return path;}
    void Flush(const Record* rows,unsigned count,const Stats& s){
        for(unsigned i=0;i<count;++i)Write(Json(rows[i]));
        if(bytes>=Limit-2048)limited=true;
        Write("{\"type\":\"status\",\"records\":"+std::to_string(s.records)+",\"dropped\":"+std::to_string(s.dropped)+
            ",\"counted\":"+std::to_string(s.counted)+",\"unvalidated\":"+std::to_string(s.unvalidated)+
            ",\"unresolved\":"+std::to_string(s.unresolved)+",\"rejected\":"+std::to_string(s.rejected)+
            ",\"reported_dot\":"+std::to_string(s.rawDamage)+",\"measured_hp_loss\":"+std::to_string(s.hpLoss)+
            ",\"pending_tasks\":"+std::to_string(s.pendingTasks)+",\"pending_applications\":"+std::to_string(s.pendingApplications)+
            ",\"limited\":"+(limited?"true":"false")+",\"error\":"+std::to_string(error)+"}\n",true);
        if(limited)limitWritten=true;
    }
};
}
