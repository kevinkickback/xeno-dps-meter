// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included after the live meter implementation; all state uses its SRW lock.
namespace {
struct DotReadToken {uint64_t epoch{},world{},actor{},revision{};};
DotReadToken ReadDot(uint64_t actor){
    AcquireSRWLockShared(&lock);
    const DotReadToken token{dotEpoch.load(std::memory_order_acquire),dotWorld.load(std::memory_order_relaxed),actor,dotTracker.Revision(actor)};
    ReleaseSRWLockShared(&lock);return token;
}
bool FreshDot(const DotReadToken& t,uint64_t actor){
    return t.actor==actor&&t.epoch==dotEpoch.load(std::memory_order_relaxed)&&t.world==dotWorld.load(std::memory_order_relaxed)&&
        (!actor||t.revision==dotTracker.Revision(actor));
}
// Caller holds lock. DoT contributes reported damage only; no hit/crit/max edits.
bool AddDotDamage(uint16_t character,uint32_t amount){
    Actor* actor=nullptr;
    for(unsigned i=0;i<meter.actorCount;++i)if(meter.actors[i].character==character){actor=&meter.actors[i];break;}
    if(!actor){
        if(!character||meter.actorCount==MaxActors)return false;
        actor=&meter.actors[meter.actorCount++];*actor={};actor->character=character;
    }
    if(amount>UINT64_MAX-actor->damage)return false;
    actor->damage+=amount;return true;
}
}

void MonadoDotEvent(Ctx* context,xeno_dot::PilotAction action,unsigned route=0){
    if(!(features.load(std::memory_order_relaxed)&DamageFeature))return;
    const xeno_dot::WindowsReader reader{};
    const auto actor=action==xeno_dot::PilotAction::producer?reader.Read<uint64_t>(context->x[0]+8).value_or(0):0;
    auto token=ReadDot(actor);if(!token.world)return;
    auto sample=xeno_dot::CapturePilot(reader,*context,action,route,token.world,GetCurrentThreadId(),GetTickCount64());
    if(sample.action==xeno_dot::PilotAction::none)return;
    sample.revision=token.revision;
    if(sample.action==xeno_dot::PilotAction::enqueue){
        AcquireSRWLockShared(&lock);const auto origin=dotTracker.Origin(sample);ReleaseSRWLockShared(&lock);
        if(origin.effectRecord){
            const auto priorEpoch=token.epoch;sample.actor=origin.actor;sample.effectRecord=origin.effectRecord;
            token=ReadDot(sample.actor);sample.revision=token.revision;
            if(token.epoch!=priorEpoch)sample.issues|=xeno_dot::PilotDisabled;
            xeno_dot::CapturePilotSource(reader,sample);
        }else sample.issues|=xeno_dot::PilotMissing;
    }
    AcquireSRWLockExclusive(&lock);
    if((features.load(std::memory_order_relaxed)&DamageFeature)&&FreshDot(token,sample.actor))dotTracker.Process(sample);
    else dotTracker.Fault(sample.time,xeno_dot::PilotDisabled);
    ReleaseSRWLockExclusive(&lock);
}
void MonadoDotLifecycle(Ctx* context,xeno_dot::Life action){
    const auto actor=action==xeno_dot::Life::construct?context->x[0]:action==xeno_dot::Life::destroy?context->x[0]+0x60:context->x[19];
    const auto token=ReadDot(actor);
    const auto sample=xeno_dot::CaptureLife(xeno_dot::WindowsReader{},*context,action,GetCurrentThreadId(),GetTickCount64());
    AcquireSRWLockExclusive(&lock);
    dotTracker.Lifecycle(sample.actor,action,sample.frame,sample.thread,sample.time,
        sample.issues|(FreshDot(token,sample.actor)?0:xeno_dot::PilotLifetime));
    ReleaseSRWLockExclusive(&lock);
}
void MonadoDotApply(Ctx* context,bool before){
    if(!(features.load(std::memory_order_relaxed)&DamageFeature))return;
    const auto token=ReadDot(context->x[22]);if(!token.world)return;
    auto sample=xeno_dot::CaptureApply(xeno_dot::WindowsReader{},*context,GetCurrentThreadId(),GetTickCount64());
    if(!sample.tick)return;
    sample.revision=token.revision;
    AcquireSRWLockExclusive(&lock);
    if(!(features.load(std::memory_order_relaxed)&DamageFeature)||!FreshDot(token,sample.actor)){
        dotTracker.Cancel(sample,xeno_dot::PilotDisabled);ReleaseSRWLockExclusive(&lock);return;
    }
    if(before){
        if(dotTracker.Begin(sample)){
            const auto now=(std::max)(sample.time,meter.lastHit);
            const bool start=!meter.active||(!meter.participantCount&&now-meter.lastHit>=QuietMs);
            dotTracker.BindFight(sample,meter.generation,start,nativeEndMarker);
        }
    }else{
        auto result=dotTracker.End(sample,meter.generation);
        if(result.result==xeno_dot::Result::counted){
            // Confirm loss before starting/resetting a fight. Remember native
            // end notifications that occurred inside the HP application.
            if(result.startFight)Start((std::max)(result.time,meter.lastHit));
            result.session=meter.generation;
        }
        const bool stored=result.result!=xeno_dot::Result::counted||
            AddDotDamage(uint16_t(result.evidence.character),uint32_t(result.amount));
        if(result.result==xeno_dot::Result::counted&&stored){
            meter.lastHit=(std::max)(meter.lastHit,result.time);lastDamageWorld.store(token.world,std::memory_order_relaxed);
            if(result.startFight&&nativeEndMarker!=result.endMarker)Finish(nativeEndTime);
            if(!meter.active)meter.ended=(std::max)(meter.ended,meter.lastHit);
        }
        dotTracker.Complete(result,stored);
    }
    ReleaseSRWLockExclusive(&lock);
}
