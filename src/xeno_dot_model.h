// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace xeno_dot {
enum class PilotAction : unsigned { none, producer, producerEnd, enqueue, delivery, deliveryEnd, receiver, retire, application, clear };
enum PilotIssue : unsigned { PilotRead=1, PilotFrame=2, PilotCapacity=4, PilotPair=8,
    PilotCopy=16, PilotMissing=32, PilotPointer=64, PilotLifetime=128, PilotReuse=256,
    PilotDuplicate=512, PilotDisabled=1024, PilotGap=2048 };
// All native keys remain inside the callback/model boundary.
struct PilotSample {
    PilotAction action{};
    std::uint64_t actor{},frame{},message{},task{},world{},time{},effectRecord{},revision{},targetId{},session{};
    std::uint32_t thread{},source{},target{},effect{},route{},character{},resolution{},issues{};
    std::int32_t amount{};
};
struct PilotEvidence {
    std::uint64_t taskId{},source{},targetId{};
    std::uint32_t effect{},route{},character{},resolution{},issues{},discardedTasks{};
    PilotAction action{};
    bool exact{};
};
// Caller serializes access. No allocation, guest reads or I/O.
class Provenance {
    struct Producer { bool used{}; PilotSample sample{}; };
    struct Task { bool used{}; PilotSample sample{}; PilotEvidence evidence{}; bool credited{}; };
    struct Delivery { bool used{},received{},applied{}; PilotSample sample{}; std::uint64_t id{}; unsigned issues{}; };
    std::array<Producer,32> producers{};
    std::array<Task,256> tasks{};
    std::array<Delivery,32> deliveries{};
    std::uint64_t nextTask{};
    Task* Find(std::uint64_t task) {for(auto& t:tasks)if(t.used&&t.sample.task==task)return &t;return nullptr;}
    Delivery* Current(std::uint32_t thread) {
        Delivery* top=nullptr;
        for(auto& d:deliveries)if(d.used&&d.sample.thread==thread&&(!top||d.sample.frame<top->sample.frame))top=&d;
        return top;
    }
public:
    void Clear(){producers={};tasks={};deliveries={};}
    void Invalidate(std::uint64_t actor){
        for(auto& p:producers)if(p.used&&p.sample.actor==actor)p.sample.issues|=PilotLifetime;
        for(auto& t:tasks)if(t.used&&t.sample.actor==actor)t.evidence.issues|=PilotLifetime;
    }
    unsigned Pending()const{unsigned n=0;for(const auto& t:tasks)n+=t.used;return n;}
    PilotSample Origin(const PilotSample& s)const{
        for(const auto& p:producers)if(p.used&&p.sample.thread==s.thread&&p.sample.frame==s.frame&&p.sample.route==s.route)return p.sample;
        return {};
    }
    PilotEvidence Process(const PilotSample& s) {
        PilotEvidence e{};e.action=s.action;e.issues=s.issues;
        if(s.action==PilotAction::producer){
            for(auto& p:producers)if(p.used&&p.sample.thread==s.thread&&p.sample.frame==s.frame){p.used=false;e.issues|=PilotPair;}
            for(auto& p:producers)if(!p.used){p={true,s};p.sample.issues|=e.issues;
                e.source=s.source;e.effect=s.effect;e.route=s.route;e.character=s.character;e.resolution=s.resolution;return e;}
            e.issues|=PilotCapacity;
        }else if(s.action==PilotAction::producerEnd){
            for(auto& p:producers)if(p.used&&p.sample.thread==s.thread&&p.sample.frame==s.frame){p.used=false;return e;}
            e.issues|=PilotMissing;
        }else if(s.action==PilotAction::enqueue){
            Producer* p=nullptr;
            for(auto& candidate:producers)if(candidate.used&&candidate.sample.thread==s.thread&&candidate.sample.frame==s.frame&&candidate.sample.route==s.route)p=&candidate;
            if(!p){e.issues|=PilotMissing;return e;}
            const auto& origin=p->sample;
            e.targetId=origin.targetId;e.source=s.source;e.effect=s.effect;e.route=origin.route;e.character=s.character;e.resolution=s.resolution;e.issues|=origin.issues;
            if(origin.effectRecord!=s.effectRecord)e.issues|=PilotCopy;
            if(origin.target!=s.target)e.issues|=PilotCopy;
            if(auto* old=Find(s.task)){old->used=false;e.issues|=PilotReuse;}
            if(!s.task||!s.message||e.issues)return e;
            if(nextTask==std::numeric_limits<std::uint64_t>::max()){e.issues|=PilotCapacity;return e;}
            for(auto& t:tasks)if(!t.used){e.taskId=++nextTask;t={true,s,e};t.sample.actor=origin.actor;return e;}
            e.issues|=PilotCapacity;
        }else if(s.action==PilotAction::delivery){
            auto* t=Find(s.task);if(!t)return e; // Generic queue also carries unrelated messages.
            e=t->evidence;e.action=s.action;e.issues|=s.issues;
            if(t->sample.target!=s.target||t->sample.amount!=s.amount)e.issues|=PilotCopy;
            for(auto& d:deliveries)if(d.used&&d.sample.thread==s.thread&&d.sample.frame==s.frame){d.used=false;e.issues|=PilotPair;}
            for(auto& d:deliveries)if(!d.used){d={true,false,false,s,e.taskId,e.issues};return e;}
            e.issues|=PilotCapacity;
        }else if(s.action==PilotAction::receiver){
            auto* d=Current(s.thread);if(!d){e.issues|=PilotMissing;return e;}
            auto* t=Find(d->sample.task);if(!t||t->evidence.taskId!=d->id){e.issues|=PilotReuse;return e;}
            e=t->evidence;e.action=s.action;e.issues|=s.issues|d->issues;
            d->received=false;
            if(s.message!=d->sample.task+0x40)e.issues|=PilotPointer;
            if(s.target!=t->sample.target||s.amount!=t->sample.amount)e.issues|=PilotCopy;
            d->issues|=e.issues;d->received=!e.issues;e.exact=d->received;
        }else if(s.action==PilotAction::deliveryEnd){
            for(auto& d:deliveries)if(d.used&&d.sample.thread==s.thread&&d.sample.frame==s.frame){
                if(auto* t=Find(d.sample.task);t&&t->evidence.taskId==d.id)e=t->evidence;
                else{e.taskId=d.id;e.issues|=PilotReuse;}
                e.action=s.action;e.issues|=d.issues|s.issues;e.exact=d.received&&!e.issues;d.used=false;return e;}
        }else if(s.action==PilotAction::retire){
            if(auto* t=Find(s.task)){e=t->evidence;e.action=s.action;e.issues|=s.issues;t->used=false;}
        }
        return e;
    }
    bool Credit(std::uint64_t id){
        for(auto& t:tasks)if(t.used&&t.evidence.taskId==id){
            if(t.credited||t.evidence.issues)return false;t.credited=true;return true;
        }
        return false;
    }
    PilotEvidence Match(std::uint64_t actor,std::uint32_t target,std::int32_t amount,std::uint32_t thread){
        PilotEvidence e{};e.action=PilotAction::application;
        auto* d=Current(thread);if(!d){e.issues=PilotMissing;return e;}
        auto* t=Find(d->sample.task);if(!t||t->evidence.taskId!=d->id){e.issues=PilotReuse;return e;}
        e=t->evidence;e.action=PilotAction::application;e.issues|=d->issues;
        if(!d->received)e.issues|=PilotPointer;
        if(t->sample.actor!=actor||t->sample.target!=target||t->sample.amount!=amount)e.issues|=PilotCopy;
        if(d->applied||t->credited)e.issues|=PilotDuplicate;
        e.exact=!e.issues;
        if(e.exact)d->applied=true;
        return e;
    }
};

enum class Life { construct, destroy, resetBegin, resetEnd };
enum class Result { observation, counted, unvalidated, unresolved, rejected, noDamage, superseded, actorLimit };
struct ApplySample {
    std::uint64_t actor{},frame{},time{},revision{};
    std::uint32_t thread{},target{},hp{},cap{},issues{};
    std::int32_t amount{};
    bool tick{},supported{},hpPresent{};
};
struct Record {
    PilotEvidence evidence{};
    Result result{};
    std::uint64_t ordinal{},time{},session{},endMarker{};
    std::int32_t amount{};
    std::uint32_t before{},after{},capBefore{},capAfter{};
    bool beforePresent{},afterPresent{},bound{},startFight{};
};
struct Stats {
    std::uint64_t records{},dropped{},counted{},unvalidated{},unresolved{},rejected{},rawDamage{},hpLoss{};
    unsigned pendingTasks{},pendingApplications{};
};
inline bool Validated(const PilotEvidence& e){
    if(e.resolution!=4||!e.character||e.character>0xffff)return false;
    // Both paths retain the effective stored source through the exact task
    // handoff. Credit the checked party character rather than an Art allowlist.
    return (e.route==1&&e.effect==106)||(e.route==2&&e.effect>=102&&e.effect<=105);
}
class Tracker {
    struct Target {std::uint64_t actor{},revision{},id{},frame{};std::uint32_t thread{};bool alive{},ready{},resetting{};};
    struct Pending {bool used{};ApplySample start{};Record record{};};
    std::array<Target,128> targets{};
    std::array<Pending,32> pending{};
    std::array<Record,512> records{};
    Provenance core;
    std::uint64_t serial{},nextTarget{};
    unsigned head{},size{};
    bool diagnostics{};
    Stats stats{};
    Target* Find(std::uint64_t actor){for(auto& t:targets)if(t.actor==actor&&t.revision)return &t;return nullptr;}
    void Emit(Record r){
        r.ordinal=++stats.records;
        if(!diagnostics)return;
        if(size==records.size()){++stats.dropped;return;}
        records[(head+size)%records.size()]=r;++size;
    }
    void Invalidate(std::uint64_t actor){
        core.Invalidate(actor);
        for(auto& p:pending)if(p.used&&p.start.actor==actor){p.record.evidence.issues|=PilotLifetime;p.record.evidence.exact=false;}
    }
public:
    void Diagnostics(bool enabled){diagnostics=enabled;}
    std::uint64_t Revision(std::uint64_t actor)const{
        for(const auto& t:targets)if(t.actor==actor&&t.revision)return t.revision;return 0;
    }
    std::uint64_t TargetId(std::uint64_t actor)const{
        for(const auto& t:targets)if(t.actor==actor&&t.alive&&t.ready)return t.id;return 0;
    }
    void Clear(std::uint64_t now,bool world=false){
        Record r{};r.time=now;r.evidence.action=PilotAction::clear;r.evidence.discardedTasks=core.Pending();
        r.evidence.issues=PilotDisabled;core.Clear();
        for(auto& p:pending)if(p.used){p.used=false;p.record.evidence.issues|=PilotDisabled;p.record.evidence.exact=false;p.record.result=Result::rejected;Emit(p.record);}
        if(world)targets={};
        Emit(r);
    }
    void Fault(std::uint64_t now,unsigned issues){Record r{};r.time=now;r.evidence.issues=issues;r.result=Result::rejected;++stats.rejected;Emit(r);}
    void Lifecycle(std::uint64_t actor,Life action,std::uint64_t frame,std::uint32_t thread,std::uint64_t now,unsigned issues=0){
        Invalidate(actor);auto* t=Find(actor);
        if(issues){if(t){t->ready=false;t->revision=++serial;}Fault(now,issues|PilotLifetime);return;}
        if(!t&&(action==Life::construct||action==Life::resetBegin)){
            for(auto& slot:targets)if(!slot.actor||!slot.alive){t=&slot;break;}
            if(!t){Fault(now,PilotCapacity);return;}
            *t={};t->actor=actor;t->id=++nextTarget;t->alive=true;
        }
        if(!t){Fault(now,PilotMissing|PilotLifetime);return;}
        if(action==Life::construct){t->alive=true;t->ready=false;t->resetting=false;t->id=++nextTarget;}
        else if(action==Life::destroy){t->alive=false;t->ready=false;t->resetting=false;}
        else if(action==Life::resetBegin){t->alive=true;t->ready=false;t->resetting=true;t->frame=frame;t->thread=thread;}
        else if(action==Life::resetEnd){
            if(!t->resetting||t->frame!=frame||t->thread!=thread){t->ready=false;t->revision=++serial;Fault(now,PilotPair|PilotLifetime);return;}
            t->resetting=false;t->ready=true;
        }
        t->revision=++serial;
    }
    PilotSample Origin(const PilotSample& s)const{return core.Origin(s);}
    void Process(PilotSample s){
        if(s.action==PilotAction::none)return;
        if(s.action==PilotAction::producer){
            s.targetId=TargetId(s.actor);
            if(!s.targetId||s.revision!=Revision(s.actor))s.issues|=PilotLifetime;
        }else if(s.action==PilotAction::enqueue){
            const auto origin=core.Origin(s);
            if(!origin.actor||!TargetId(origin.actor)||origin.revision!=Revision(origin.actor)||s.revision!=origin.revision)s.issues|=PilotLifetime;
        }
        const auto e=core.Process(s);
        if(!e.taskId&&!e.issues&&s.action!=PilotAction::producer)return;
        Record r{};r.time=s.time;r.evidence=e;r.amount=s.amount;Emit(r);
    }
    bool Begin(const ApplySample& s){
        if(!s.tick)return false;
        auto e=core.Match(s.actor,s.target,s.amount,s.thread);e.issues|=s.issues;
        if(!s.supported||!s.hpPresent)e.issues|=PilotRead;
        if(!TargetId(s.actor)||Revision(s.actor)!=s.revision)e.issues|=PilotLifetime;
        e.exact=e.exact&&!e.issues;
        for(auto& p:pending)if(p.used&&p.start.thread==s.thread&&p.start.frame==s.frame){p.used=false;Fault(s.time,PilotPair);e.issues|=PilotPair;e.exact=false;}
        for(auto& p:pending)if(!p.used){
            p={};p.used=true;p.start=s;p.record.evidence=e;p.record.time=s.time;p.record.amount=s.amount;
            p.record.before=s.hp;p.record.capBefore=s.cap;p.record.beforePresent=s.hpPresent;
            return e.exact&&Validated(e)&&s.amount>0&&s.hp>0;
        }
        Fault(s.time,PilotCapacity);return false;
    }
    void BindFight(const ApplySample& s,std::uint64_t session,bool start=false,std::uint64_t end=0){
        for(auto& p:pending)if(p.used&&p.start.thread==s.thread&&p.start.frame==s.frame){
            p.record.session=session;p.record.bound=true;p.record.startFight=start;p.record.endMarker=end;}
    }
    void Cancel(const ApplySample& s,unsigned issues){
        for(auto& p:pending)if(p.used&&p.start.thread==s.thread&&p.start.frame==s.frame){
            p.used=false;p.record.evidence.issues|=issues;p.record.evidence.exact=false;p.record.result=Result::rejected;Complete(p.record);return;
        }
        Fault(s.time,issues);
    }
    Record End(const ApplySample& s,std::uint64_t session){
        Record r{};
        if(!s.tick)return r;
        for(auto& p:pending)if(p.used&&p.start.thread==s.thread&&p.start.frame==s.frame){
            p.used=false;r=p.record;r.after=s.hp;r.capAfter=s.cap;r.afterPresent=s.hpPresent;r.evidence.issues|=s.issues;
            if(p.start.cap!=s.cap)r.evidence.issues|=PilotCopy;
            if(p.start.actor!=s.actor||p.start.target!=s.target||p.start.amount!=s.amount)r.evidence.issues|=PilotCopy;
            if(!s.supported||!s.hpPresent)r.evidence.issues|=PilotRead;
            if(!TargetId(s.actor)||Revision(s.actor)!=p.start.revision||s.revision!=p.start.revision)r.evidence.issues|=PilotLifetime;
            if(r.evidence.issues||!r.evidence.exact)r.result=Result::rejected;
            else if(r.evidence.resolution!=4||!r.evidence.character)r.result=Result::unresolved;
            else if(!Validated(r.evidence))r.result=Result::unvalidated;
            else if(r.amount<=0||!r.before||r.after==r.before)r.result=Result::noDamage;
            else if(r.after>r.before||r.before-r.after!=(std::min)(std::uint32_t(r.amount),r.before)){
                r.result=Result::rejected;r.evidence.issues|=PilotCopy;
            }else if(!r.bound||r.session!=session)r.result=Result::superseded;
            else if(!core.Credit(r.evidence.taskId)){r.result=Result::rejected;r.evidence.issues|=PilotReuse;}
            else r.result=Result::counted;
            r.evidence.exact=r.evidence.exact&&!r.evidence.issues;return r;
        }
        r.time=s.time;r.evidence.issues=PilotMissing;r.result=Result::rejected;return r;
    }
    void Complete(Record r,bool stored=true){
        if(r.result==Result::counted&&!stored)r.result=Result::actorLimit;
        if(r.result==Result::counted){++stats.counted;stats.rawDamage+=std::uint32_t(r.amount);stats.hpLoss+=r.before-r.after;}
        else if(r.result==Result::unvalidated)++stats.unvalidated;
        else if(r.result==Result::unresolved)++stats.unresolved;
        else if(r.result==Result::rejected||r.result==Result::actorLimit||r.result==Result::superseded)++stats.rejected;
        Emit(r);
    }
    unsigned Drain(Record* output,unsigned limit){const auto n=(std::min)(limit,size);
        for(unsigned i=0;i<n;++i)output[i]=records[(head+i)%records.size()];head=(head+n)%records.size();size-=n;return n;}
    Stats Snapshot()const{auto s=stats;s.pendingTasks=core.Pending();for(const auto& p:pending)s.pendingApplications+=p.used;return s;}
};
}
