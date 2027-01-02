// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/xeno_dps.cpp"
#include <cassert>
#include <cstring>
#include <memory>
#ifdef NDEBUG
#error "DoT checks require assertions."
#endif
namespace fixture {
using namespace xeno_dot;
void Init(Tracker& m){m.Lifecycle(100,Life::construct,0,1,0);m.Lifecycle(100,Life::resetBegin,800,1,0);m.Lifecycle(100,Life::resetEnd,800,1,0);}
PilotSample Producer(const Tracker& m,unsigned character=4,unsigned effect=102,unsigned route=2){
    PilotSample s{};s.action=PilotAction::producer;s.actor=100;s.frame=1000;s.thread=1;s.source=7;s.target=8;
    s.effect=effect;s.route=route;s.character=character;s.resolution=4;s.effectRecord=3000;s.revision=m.Revision(100);return s;
}
void Queue(Tracker& m,unsigned character=4,unsigned effect=102,unsigned route=2,std::uint64_t task=5000,std::int32_t amount=20,unsigned resolution=4){
    auto s=Producer(m,character,effect,route);s.resolution=resolution;m.Process(s);s.action=PilotAction::enqueue;s.task=task;s.message=4000;s.amount=amount;m.Process(s);
    s.action=PilotAction::producerEnd;m.Process(s);
}
PilotSample Delivery(std::uint64_t task=5000,std::int32_t amount=20){
    PilotSample s{};s.action=PilotAction::delivery;s.task=task;s.frame=900;s.thread=2;s.message=task+0x30;s.target=8;s.amount=amount;return s;
}
void Deliver(Tracker& m,std::uint64_t task=5000,std::int32_t amount=20){auto s=Delivery(task,amount);m.Process(s);s.action=PilotAction::receiver;s.message=task+0x40;m.Process(s);}
ApplySample Apply(const Tracker& m,std::int32_t amount=20){
    ApplySample s{};s.actor=100;s.frame=850;s.thread=2;s.target=8;s.amount=amount;s.hp=s.cap=100;
    s.tick=s.supported=s.hpPresent=true;s.revision=m.Revision(100);return s;
}
Record Complete(Tracker& m,ApplySample s,std::uint32_t hp,std::uint64_t fight=1){
    if(m.Begin(s))m.BindFight(s,fight);s.hp=hp;auto r=m.End(s,fight);m.Complete(r);return r;
}
template<class T> void Put(std::uint64_t address,T value){*reinterpret_cast<T*>(address)=value;}
}
int main(){
    using namespace xeno_dot;using namespace fixture;
    auto m=std::make_unique<Tracker>();m->Diagnostics(true);Init(*m);Queue(*m);Deliver(*m);
    {
        Provenance core;auto p=Producer(*m);core.Process(p);p.action=PilotAction::enqueue;p.message=4000;p.task=5000;p.amount=20;core.Process(p);
        auto d=Delivery();core.Process(d);d.action=PilotAction::receiver;d.message=5000+0x40;assert(core.Process(d).exact);
        d.action=PilotAction::retire;core.Process(d);d.action=PilotAction::deliveryEnd;
        const auto ended=core.Process(d);assert(ended.taskId&&!ended.exact&&(ended.issues&PilotReuse));
    }
    auto s=Apply(*m);auto r=Complete(*m,s,80);assert(r.result==Result::counted&&r.evidence.exact&&m->Snapshot().rawDamage==20);
    assert(Complete(*m,s,80).result==Result::rejected);
    auto end=Delivery();end.action=PilotAction::deliveryEnd;m->Process(end);Deliver(*m);
    assert(!m->Begin(s)); // Already-credited task cannot restart a finished fight.
    assert(m->End(s,1).result==Result::rejected);
    auto retired=Delivery();retired.action=PilotAction::retire;m->Process(retired);assert(!m->Snapshot().pendingTasks);
    m->Clear(0);Init(*m);Queue(*m,7,103,2,6000,991);Deliver(*m,6000,991);
    s=Apply(*m,991);s.hp=373;s.cap=1000;r=Complete(*m,s,0);
    assert(r.result==Result::counted&&r.amount==991&&r.before-r.after==373); // Same reported-damage basis as ordinary hits.
    for(const auto test:std::array<std::array<unsigned,4>,23>{{
        {6,102,2,1},{7,103,2,1},{4,102,2,1},{6,104,2,1},{6,105,2,1},
        {5,102,2,1},{6,103,2,1},{7,104,2,1},{7,105,2,1},{7,106,1,1},
        {6,106,2,0},{6,107,2,0},{7,108,2,0},{7,109,2,0},
        {6,103,1,0},{7,104,1,0},{7,105,1,0},{1,105,2,1},
        {1,107,1,0},{14,108,1,0},{15,109,1,0},{65535,106,1,1},{65536,106,1,0}}}){
        m->Clear(0);Init(*m);Queue(*m,test[0],test[1],test[2]);Deliver(*m);
        r=Complete(*m,Apply(*m),80);
        const bool valid=test[3]!=0;
        assert(r.result==(valid?Result::counted:Result::unvalidated));
    }
    // The same DoT/amount can belong to distinct owners; reverse delivery must
    // retain each queued source rather than the newest producer's character.
    for(unsigned effectId=102;effectId<=105;++effectId){
        m->Clear(0);Init(*m);const auto priorDamage=m->Snapshot().rawDamage;
        Queue(*m,1,effectId,2,5000);Queue(*m,3,effectId,2,6000);
        Deliver(*m,6000);r=Complete(*m,Apply(*m),80);assert(r.result==Result::counted&&r.evidence.character==3);
        auto finish=Delivery(6000);finish.action=PilotAction::deliveryEnd;m->Process(finish);finish.action=PilotAction::retire;m->Process(finish);
        Deliver(*m,5000);r=Complete(*m,Apply(*m),80);assert(r.result==Result::counted&&r.evidence.character==1);
        finish=Delivery(5000);finish.action=PilotAction::deliveryEnd;m->Process(finish);finish.action=PilotAction::retire;m->Process(finish);
        assert(m->Snapshot().rawDamage-priorDamage==40&&!m->Snapshot().pendingTasks);
        for(unsigned resolution=0;resolution<4;++resolution){
            m->Clear(0);Init(*m);Queue(*m,1,effectId,2,5000,20,resolution);Deliver(*m);
            assert(Complete(*m,Apply(*m),80).result==Result::unresolved);
        }
        for(const auto character:{0U,65536U}){
            m->Clear(0);Init(*m);Queue(*m,character,effectId);Deliver(*m);
            r=Complete(*m,Apply(*m),80);assert(r.result==(character?Result::unvalidated:Result::unresolved));
        }
    }
    m->Clear(0);Init(*m);Queue(*m);Deliver(*m);
    s=Apply(*m);assert(m->Begin(s));m->BindFight(s,1);s.hp=80;assert(m->End(s,2).result==Result::superseded);
    // Replay the named-Art trace's 11 Poison ticks and 4/4/2 Chill ticks.
    m->Clear(0);Init(*m);const auto rawBefore=m->Snapshot().rawDamage;unsigned tick=0;
    for(const auto series:std::array<std::array<unsigned,3>,4>{{{105,426,11},{104,625,4},{104,419,4},{104,422,2}}}){
        for(unsigned i=0;i<series[2];++i){
            const auto queued=7000ULL+512ULL*tick++;Queue(*m,6,series[0],2,queued,series[1]);Deliver(*m,queued,series[1]);
            auto sample=Apply(*m,series[1]);sample.hp=sample.cap=100000;
            assert(Complete(*m,sample,100000-series[1]).result==Result::counted);
            auto finish=Delivery(queued,series[1]);finish.action=PilotAction::deliveryEnd;m->Process(finish);
            finish.action=PilotAction::retire;m->Process(finish);
        }
    }
    assert(tick==21&&m->Snapshot().rawDamage-rawBefore==9706&&!m->Snapshot().pendingTasks);
    m->Clear(0);Init(*m);Queue(*m);Deliver(*m);s=Apply(*m);assert(m->Begin(s));m->BindFight(s,1);
    m->Lifecycle(100,Life::resetBegin,800,1,0);m->Lifecycle(100,Life::resetEnd,800,1,0);
    s.hp=80;s.revision=m->Revision(100);assert(m->End(s,1).result==Result::rejected);
    m->Clear(0);Init(*m);Queue(*m);Deliver(*m);s=Apply(*m);assert(m->Begin(s));m->BindFight(s,1);
    m->Process(retired);s.hp=80;assert(m->End(s,1).result==Result::rejected);
    m->Clear(0);Init(*m);Queue(*m);Deliver(*m);assert(Complete(*m,Apply(*m),100).result==Result::noDamage);
    m->Clear(0);Init(*m);Queue(*m,4,102,2,5000,-20);Deliver(*m,5000,-20);assert(Complete(*m,Apply(*m,-20),100).result==Result::noDamage);
    m->Clear(0);Init(*m);Queue(*m);auto d=Delivery();m->Process(d);d.action=PilotAction::receiver;d.message=5000+0x41;m->Process(d);
    assert(Complete(*m,Apply(*m),80).result==Result::rejected);
    m->Clear(0);Init(*m);Queue(*m);Deliver(*m);s=Apply(*m);assert(m->Begin(s));m->BindFight(s,1);m->Clear(0);s.hp=80;assert(m->End(s,1).result==Result::rejected);
    // Diagnostic saturation never changes synchronous attribution eligibility.
    for(unsigned i=0;i<600;++i)m->Fault(0,PilotRead);assert(m->Snapshot().dropped);
    m->Clear(0);Init(*m);Queue(*m);Deliver(*m);assert(Complete(*m,Apply(*m),80).result==Result::counted);

    // Live metrics: DoT changes damage only, preserving crit denominator/max.
    meter={};Start(1000);meter.actorCount=1;meter.actors[0]={.identity=123,.damage=100,.character=4,.highestHit=90,.hits=4,.criticalHits=2};
    assert(AddDotDamage(4,200));assert(meter.actors[0].damage==300&&meter.actorCount==1);
    assert(meter.actors[0].highestHit==90&&meter.actors[0].hits==4&&meter.actors[0].criticalHits==2);
    assert(ElapsedSeconds(meter,3000)==2&&meter.actors[0].damage/ElapsedSeconds(meter,3000)==150);
    assert(AddDotDamage(6,10)&&meter.actorCount==2&&!meter.actors[1].hits&&!meter.actors[1].highestHit);

    // Real checked adapters and production callbacks with mapped guest memory.
    constexpr std::uint64_t base=0x7101000000ULL,slotPage=0x7100bd0000ULL;
    assert(VirtualAlloc(reinterpret_cast<void*>(base),0x20000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(VirtualAlloc(reinterpret_cast<void*>(slotPage),0x4000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    const auto helper=base+0x2000,target=base+0x3000,targetNode=base+0x4000,hpActor=base+0x10000;
    const auto registry=base+0x6000,entries=base+0x7000,party=base+0x8000,effect=base+0x9000,task=base+0xb000,callerSp=base+0xc000;
    Put(base+0x1130,base+0x5000);Put(0x7100bd34c0ULL,base+0x5800);Put(base+0x5800,std::int32_t{0});Put(base+0x5000,registry);
    Put(registry+0x78,std::uint32_t{8});Put(registry+0x8c,std::uint32_t{0xffff});Put(registry+0x58,entries);
    Put(entries+7*16,party);Put(entries+7*16+8,std::uint32_t{7});Put(party+0x30,std::uint32_t{2});Put(party+0xac,std::uint16_t{4});
    Put(helper,target);Put(helper+8,hpActor);Put(target+0x38,targetNode);Put(targetNode+0x34,std::uint32_t{8});Put(hpActor,EnemyVtable);
    Put(effect,std::uint32_t{7});Put(effect+6,std::uint16_t{102});
    Put(hpActor+EnemyHpBlock+8,std::uint32_t{100});Put(hpActor+EnemyHpBlock+0xe8,std::uint32_t{100});
    meter={};dotTracker.Clear(0,true);SetFeatures(DamageFeature);MonadoDpsObserveWorld(base);
    Ctx life{};life.x[0]=hpActor;MonadoDotLifecycle(&life,Life::construct);
    life.x[19]=hpActor;life.x[31]=base+0xa000;life.x[29]=life.x[31]+0x40;
    MonadoDotLifecycle(&life,Life::resetBegin);MonadoDotLifecycle(&life,Life::resetEnd);
    Ctx producer{};producer.x[0]=helper;producer.x[1]=effect;producer.x[31]=callerSp+0x180;
    const auto unchanged=producer;MonadoDotEvent(&producer,PilotAction::producer,2);assert(!std::memcmp(&producer,&unchanged,sizeof(producer)));
    Ctx enqueue{};enqueue.x[0]=task;enqueue.x[31]=callerSp-0x40;enqueue.x[29]=enqueue.x[31]+8;enqueue.x[21]=callerSp+0x40;
    Put(enqueue.x[29]+8,0x71004d3004ULL);Put(enqueue.x[21]+8,std::uint32_t{0x11});Put(task+0x38,std::uint32_t{0x11});
    Put(enqueue.x[21]+0x10,std::uint32_t{8});Put(enqueue.x[21]+0x14,std::int32_t{20});Put(task+0x40,std::uint32_t{8});Put(task+0x44,std::int32_t{20});
    MonadoDotEvent(&enqueue,PilotAction::enqueue);producer.x[31]=callerSp;MonadoDotEvent(&producer,PilotAction::producerEnd,2);
    Ctx delivery{};delivery.x[19]=task;delivery.x[1]=task+0x30;delivery.x[31]=base+0xd000;delivery.x[29]=delivery.x[31]+0x10;
    MonadoDotEvent(&delivery,PilotAction::delivery);Ctx receiver{};receiver.x[1]=task+0x40;MonadoDotEvent(&receiver,PilotAction::receiver);
    Ctx application{};application.x[22]=hpActor;application.x[19]=8;application.x[24]=1;application.x[25]=20;
    application.x[31]=base+0xd100;application.x[29]=application.x[31]+0x50;Put(application.x[29]+8,0x710043f928ULL);
    Start(GetTickCount64());MonadoDotApply(&application,true);const auto fight=meter.generation;assert(meter.active);
    MonadoDpsBattleResult();Put(hpActor+EnemyHpBlock+8,std::uint32_t{80});MonadoDotApply(&application,false);
    assert(!meter.active&&meter.generation==fight&&meter.actorCount==1&&meter.actors[0].damage==20);
    assert(!meter.actors[0].hits&&!meter.actors[0].criticalHits&&!meter.actors[0].highestHit);
    meter.active=true;meter.participantCount=1;
    Ctx ordinary{};ordinary.x[31]=base+0xe900;ordinary.x[29]=ordinary.x[31]+0x130;
    ordinary.x[21]=ordinary.x[31]+0x10;ordinary.x[19]=base+0xe000;ordinary.x[8]=CriticalHitFlag;ordinary.v[0].s32[0]=100;
    Put(ordinary.x[29]-0x10,party);Put(ordinary.x[29]-8,std::uint32_t{2});
    Put(ordinary.x[29]-0x20,hpActor);Put(ordinary.x[29]-0x18,std::uint32_t{4});
    Put(ordinary.x[21]+0x10,std::uint32_t{7});Put(ordinary.x[21]+0x20,std::int32_t{100});Put(ordinary.x[21]+0x2c,std::uint32_t{CriticalHitFlag});
    Put(base+0xe008,base+0xe100);Put(base+0xe100,base+0xe200);Put(base+0xe200+0x678,base);
    MonadoDpsDamage(&ordinary,true);
    assert(meter.actorCount==1&&meter.actors[0].damage==120&&meter.actors[0].hits==1&&meter.actors[0].criticalHits==1&&meter.actors[0].highestHit==100);
    MonadoDotEvent(&delivery,PilotAction::deliveryEnd);MonadoDotEvent(&delivery,PilotAction::delivery);MonadoDotEvent(&receiver,PilotAction::receiver);
    MonadoDotApply(&application,true);Put(hpActor+EnemyHpBlock+8,std::uint32_t{60});MonadoDotApply(&application,false);
    assert(meter.generation==fight&&meter.actors[0].damage==120); // Duplicate cannot clear/restart the old fight.
    Ctx retire{};retire.x[0]=task;MonadoDotEvent(&retire,PilotAction::retire);assert(!dotTracker.Snapshot().pendingTasks);
    MonadoDpsBattleResult();
    const auto oldFight=meter.generation,oldDamage=meter.actors[0].damage;
    const auto task2=task+0x200;producer.x[31]=callerSp+0x180;MonadoDotEvent(&producer,PilotAction::producer,2);
    enqueue.x[0]=task2;Put(task2+0x38,std::uint32_t{0x11});Put(task2+0x40,std::uint32_t{8});Put(task2+0x44,std::int32_t{20});
    MonadoDotEvent(&enqueue,PilotAction::enqueue);producer.x[31]=callerSp;MonadoDotEvent(&producer,PilotAction::producerEnd,2);
    delivery.x[19]=task2;delivery.x[1]=task2+0x30;receiver.x[1]=task2+0x40;
    MonadoDotEvent(&delivery,PilotAction::delivery);MonadoDotEvent(&receiver,PilotAction::receiver);
    MonadoDotApply(&application,true);MonadoDotApply(&application,false);
    assert(!meter.active&&meter.generation==oldFight&&meter.actors[0].damage==oldDamage);
    MonadoDotEvent(&delivery,PilotAction::deliveryEnd);retire.x[0]=task2;MonadoDotEvent(&retire,PilotAction::retire);
    Put(hpActor+EnemyHpBlock+0xe8,std::uint32_t{10000});Put(hpActor+EnemyHpBlock+8,std::uint32_t{10000});
    MonadoDotLifecycle(&life,Life::resetBegin);MonadoDotLifecycle(&life,Life::resetEnd);
    unsigned sequence=0;std::uint32_t dotDamage=0;std::array<std::uint32_t,8> expected{};
    // Exercise all five additions through checked guest reads and production callbacks.
    for(const auto art:std::array<std::array<unsigned,3>,5>{{{104,625,6},{105,426,6},{103,300,6},{104,400,7},{105,500,7}}}){
        Put(party+0xac,std::uint16_t(art[2]));
        const auto nextTask=task+0x400+0x200*sequence++;Put(effect+6,std::uint16_t(art[0]));
        producer.x[31]=callerSp+0x180;MonadoDotEvent(&producer,PilotAction::producer,2);
        enqueue.x[0]=nextTask;Put(enqueue.x[21]+0x14,std::int32_t(art[1]));Put(nextTask+0x38,std::uint32_t{0x11});
        Put(nextTask+0x40,std::uint32_t{8});Put(nextTask+0x44,std::int32_t(art[1]));MonadoDotEvent(&enqueue,PilotAction::enqueue);
        producer.x[31]=callerSp;MonadoDotEvent(&producer,PilotAction::producerEnd,2);
        delivery.x[19]=nextTask;delivery.x[1]=nextTask+0x30;receiver.x[1]=nextTask+0x40;application.x[25]=art[1];
        MonadoDotEvent(&delivery,PilotAction::delivery);MonadoDotEvent(&receiver,PilotAction::receiver);MonadoDotApply(&application,true);
        dotDamage+=art[1];expected[art[2]]+=art[1];Put(hpActor+EnemyHpBlock+8,std::uint32_t(10000-dotDamage));MonadoDotApply(&application,false);
        assert(meter.actorCount==(art[2]==6?1:2));
        for(unsigned i=0;i<meter.actorCount;++i){
            const auto& actor=meter.actors[i];assert(actor.damage==expected[actor.character]);
            assert(!actor.hits&&!actor.criticalHits&&!actor.highestHit);
        }
        MonadoDotEvent(&delivery,PilotAction::deliveryEnd);retire.x[0]=nextTask;MonadoDotEvent(&retire,PilotAction::retire);
    }
    assert(dotDamage==2251&&expected[6]==1351&&expected[7]==900&&!dotTracker.Snapshot().pendingTasks);
    // All supported effects: every named party row, both producer frame layouts, and
    // exact-once credit independent of the ordinary hit's crit/highest metrics.
    for(const auto path:std::array<std::array<unsigned,2>,5>{{{106,1},{102,2},{103,2},{104,2},{105,2}}})
    for(unsigned character=1;character<=27;++character){
        Put(party+0xac,std::uint16_t(character));Put(effect+6,std::uint16_t(path[0]));
        Put(hpActor+EnemyHpBlock+8,std::uint32_t{10000});
        MonadoDotLifecycle(&life,Life::resetBegin);MonadoDotLifecycle(&life,Life::resetEnd);
        meter={};Start(GetTickCount64());meter.actorCount=1;
        meter.actors[0]={.identity=party,.damage=749,.character=std::uint16_t(character),.highestHit=749,.hits=4,.criticalHits=2};
        const auto nextTask=task+0x1000;
        producer.x[31]=callerSp+(path[1]==1?0x1a0:0x180);MonadoDotEvent(&producer,PilotAction::producer,path[1]);
        Put(enqueue.x[29]+8,path[1]==1?0x71004d2b24ULL:0x71004d3004ULL);enqueue.x[0]=nextTask;
        Put(enqueue.x[21]+0x14,std::int32_t{100});Put(nextTask+0x38,std::uint32_t{0x11});
        Put(nextTask+0x40,std::uint32_t{8});Put(nextTask+0x44,std::int32_t{100});MonadoDotEvent(&enqueue,PilotAction::enqueue);
        producer.x[31]=callerSp;MonadoDotEvent(&producer,PilotAction::producerEnd,path[1]);
        delivery.x[19]=nextTask;delivery.x[1]=nextTask+0x30;receiver.x[1]=nextTask+0x40;application.x[25]=100;
        MonadoDotEvent(&delivery,PilotAction::delivery);MonadoDotEvent(&receiver,PilotAction::receiver);
        MonadoDotApply(&application,true);Put(hpActor+EnemyHpBlock+8,std::uint32_t{9900});MonadoDotApply(&application,false);
        assert(meter.actorCount==1&&meter.actors[0].character==character&&meter.actors[0].damage==849);
        assert(meter.actors[0].hits==4&&meter.actors[0].criticalHits==2&&meter.actors[0].highestHit==749);
        MonadoDotApply(&application,true);Put(hpActor+EnemyHpBlock+8,std::uint32_t{9800});MonadoDotApply(&application,false);
        assert(meter.actorCount==1&&meter.actors[0].damage==849);
        MonadoDotEvent(&delivery,PilotAction::deliveryEnd);retire.x[0]=nextTask;MonadoDotEvent(&retire,PilotAction::retire);
        assert(!dotTracker.Snapshot().pendingTasks);
    }
    // Checked resolution rejects a non-party actor even if its character field
    // looks valid; a missing/mismatched registry key is not an owner either.
    PilotSample sourceProbe{};sourceProbe.world=base;sourceProbe.source=7;
    Put(party+0x30,std::uint32_t{3});ResolvePilot(WindowsReader{},sourceProbe);
    assert(sourceProbe.resolution==3&&!sourceProbe.character);
    Put(party+0x30,std::uint32_t{2});Put(entries+7*16+8,std::uint32_t{6});ResolvePilot(WindowsReader{},sourceProbe);
    assert(sourceProbe.resolution==2&&!sourceProbe.character);
    assert(VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE));assert(VirtualFree(reinterpret_cast<void*>(slotPage),0,MEM_RELEASE));
    auto traced=std::make_unique<Tracker>();traced->Diagnostics(true);Init(*traced);Queue(*traced);Deliver(*traced);
    assert(Complete(*traced,Apply(*traced),80).result==Result::counted);
    auto deliveryEnd=Delivery();deliveryEnd.action=PilotAction::deliveryEnd;traced->Process(deliveryEnd);traced->Process(retired);
    for(const auto pair:std::array<std::array<unsigned,2>,3>{{{6,103},{7,104},{7,105}}}){
        const auto next=6000ULL+pair[1]*512ULL;Queue(*traced,pair[0],pair[1],2,next);Deliver(*traced,next);
        assert(Complete(*traced,Apply(*traced),80).result==Result::counted);
        auto finish=Delivery(next);finish.action=PilotAction::deliveryEnd;traced->Process(finish);
        finish.action=PilotAction::retire;traced->Process(finish);
    }
    std::filesystem::path tracePath;
    {
    Trace trace;trace.Start(std::filesystem::current_path()/"dot-fixture-logs",xc1dePort?2:1,"fixture");
    const auto flush=[&]{std::array<Record,512> rows{};const auto n=traced->Drain(rows.data(),unsigned(rows.size()));trace.Flush(rows.data(),n,traced->Snapshot());};
    flush();
    for(const auto path:std::array<std::array<unsigned,2>,5>{{{106,1},{102,2},{103,2},{104,2},{105,2}}}){
        for(unsigned character=1;character<=27;++character){
            const auto next=100000ULL+character*512ULL;Queue(*traced,character,path[0],path[1],next,100);Deliver(*traced,next,100);
            assert(Complete(*traced,Apply(*traced,100),0).result==Result::counted);
            auto finish=Delivery(next,100);finish.action=PilotAction::deliveryEnd;traced->Process(finish);
            finish.action=PilotAction::retire;traced->Process(finish);
        }
        flush(); // Keep the bounded diagnostic ring below capacity.
    }
    Queue(*traced,5,107,1,6000);Deliver(*traced,6000);assert(Complete(*traced,Apply(*traced),80).result==Result::unvalidated);
    auto excludedEnd=Delivery(6000);excludedEnd.action=PilotAction::deliveryEnd;traced->Process(excludedEnd);
    excludedEnd.action=PilotAction::retire;traced->Process(excludedEnd);
    flush();tracePath=trace.Path();
    }
    std::filesystem::copy_file(tracePath,std::filesystem::current_path()/(xc1dePort?"dot-fixture-2.jsonl":"dot-fixture-1.jsonl"),std::filesystem::copy_options::overwrite_existing);
    std::puts("PASS: validated DoT totals/DPS, unchanged crit/max, exact native handoff, killing/late/duplicate ticks, lifecycle guards and unvalidated exclusions");
}
