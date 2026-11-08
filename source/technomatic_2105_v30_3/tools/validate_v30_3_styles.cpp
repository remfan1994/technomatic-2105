// Focused TECHNOMATIC 2105 v0.30.3 generation-style validation.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "../app/src/main/cpp/MusicEngine.h"
#undef private

using Engine=rb::MusicEngine;

static uint64_t mix64(uint64_t h,uint64_t v) {
    h^=v+0x9e3779b97f4a7c15ULL+(h<<6u)+(h>>2u);
    return h*0xbf58476d1ce4e5b9ULL;
}

static uint64_t foregroundSignature(Engine& e,int phrases=128) {
    uint64_t h=1469598103934665603ULL;
    for(int step=0;step<phrases*16;++step) {
        const auto p=e.phrasePlanForStep(step);
        h=mix64(h,static_cast<uint64_t>(static_cast<int>(p.section)));
        h=mix64(h,static_cast<uint64_t>(static_cast<int>(p.role)));
        h=mix64(h,static_cast<uint64_t>(static_cast<int>(p.device)));
        h=mix64(h,static_cast<uint64_t>(p.instrumentSlot+17));
        const auto n=e.foregroundNoteForStep(step,e.currentChordRoot(step));
        h=mix64(h,static_cast<uint64_t>(n.rest?999:n.degree+1000));
        h=mix64(h,static_cast<uint64_t>(static_cast<int>(std::lround(n.gate*10000))));
        h=mix64(h,static_cast<uint64_t>(static_cast<int>(std::lround(n.duration*10000))));
    }
    return h;
}

static bool v32ReferencePreserved(int& compared) {
    compared=0;
    std::ifstream input("tools/validation/pre33_style_reference.csv");
    std::string line;
    if(!std::getline(input,line))return false;
    while(std::getline(input,line)&&compared<96) {
        std::istringstream row(line);std::array<std::string,4> f{};std::string value;int k=0;
        while(k<4&&std::getline(row,value,','))f[k++]=value;
        if(k!=4||std::stoi(f[1])==0)continue;
        const uint32_t seed=static_cast<uint32_t>(std::stoull(f[0]));
        Engine e;e.prepare(48000);e.mForcedGenerationStyle=32;e.reset(seed);
        if(e.mPattern.intent!=std::stoi(f[1])||e.mCurrentCandidateIndex!=std::stoi(f[2])||
           foregroundSignature(e)!=std::stoull(f[3]))return false;
        ++compared;
    }
    return compared==96;
}

struct BoundarySurvey {int seeds=0;long long eligible=0,overOctave=0;int maxLeap=0;};
static BoundarySurvey boundarySurvey(int style,int intentFilter,int targetSeeds=48,int phrases=160) {
    BoundarySurvey out;
    for(uint32_t i=1;i<=4096u&&out.seeds<targetSeeds;++i) {
        const uint32_t seed=i*2654435761u;
        Engine e;e.prepare(48000);e.mForcedGenerationStyle=style;e.reset(seed);
        if(intentFilter>=0&&e.mPattern.intent!=intentFilter)continue;
        ++out.seeds;int previousLast=-1,previousOwner=-1;
        for(int phrase=0;phrase<phrases;++phrase) {
            const int start=phrase*16;const auto plan=e.phrasePlanForStep(start);
            int first=-1,last=-1;
            for(int k=0;k<16;++k) {
                const auto n=e.foregroundNoteForStep(start+k,e.currentChordRoot(start+k));
                if(n.rest||n.gate<=.04f||n.instrumentSlot!=plan.instrumentSlot)continue;
                const int midi=e.scaleDegreeToMidi(n.degree,n.octave);
                if(first<0)first=midi;
                last=midi;
            }
            if(previousLast>=0&&first>=0&&previousOwner==plan.instrumentSlot) {
                ++out.eligible;const int leap=std::abs(first-previousLast);
                out.maxLeap=std::max(out.maxLeap,leap);if(leap>12)++out.overOctave;
            }
            previousLast=last;previousOwner=plan.instrumentSlot;
        }
    }
    return out;
}

static std::string terminalShape(Engine& e,int cycle) {
    const int length=e.mComposition.developmentCycle;
    const int intro=e.effectiveIntroPhrases();
    std::ostringstream out;
    for(int offset=3;offset>=1;--offset) {
        const auto p=e.phrasePlanForStep((intro+cycle*length+length-offset)*16);
        out<<static_cast<int>(p.section)<<':'<<static_cast<int>(p.role)<<':'
           <<static_cast<int>(p.device)<<':'<<(p.resolves?1:0)<<':'<<(p.continuation?1:0)<<'|';
    }
    return out.str();
}

static int terminalShapeCount(Engine& e) {
    std::set<std::string> shapes;
    for(int cycle=0;cycle<12;++cycle)shapes.insert(terminalShape(e,cycle));
    return static_cast<int>(shapes.size());
}

static int midiFromHz(float hz) {
    return static_cast<int>(std::lround(69+12*std::log2(std::max(1.0f,hz)/440.0f)));
}

static double harmonyMotion(uint32_t seed,int style) {
    Engine e;e.prepare(48000);e.mForcedGenerationStyle=style;e.reset(seed);
    std::vector<int> previous;double movement=0;int moves=0;
    for(int bar=0;bar<96;++bar) {
        for(auto& voice:e.mPads)voice.active=false;
        e.triggerPad(e.currentChordRoot(bar*16),.30f,1.0f,0,.5f);
        const auto& pad=e.mPads[0];std::vector<int> now;
        for(int i=0;i<pad.count;++i)now.push_back(midiFromHz(pad.freq[i]));
        for(std::size_t i=0;i<std::min(previous.size(),now.size());++i){movement+=std::abs(now[i]-previous[i]);++moves;}
        previous=now;
    }
    return moves?movement/moves:0;
}

static int supportCount(const Engine::Composition& c) {
    int n=0;
    const float lanes[]={c.useArp,c.useCounter,c.useStab,c.useDrone,c.useSpark,c.useEcho,c.useOrbit,c.useBloom,
        c.useGlyph,c.useSub,c.useSheen,c.usePluck,c.useBell,c.usePulse,c.useComet,c.useRotor};
    for(float v:lanes)if(v>.02f)++n;
    return n;
}

int main() {
    bool ok=true;int checks=0;
    auto require=[&](bool condition,const char* label){++checks;std::cout<<(condition?"PASS ":"FAIL ")<<label<<'\n';ok=ok&&condition;};

    std::array<std::array<int,2>,4> distribution{};bool serialized=true,ensembleSame=true;
    for(int i=1;i<=1024;++i) {
        const uint32_t seed=static_cast<uint32_t>(i)*2654435761u;
        Engine automatic;automatic.prepare(48000);automatic.reset(seed);
        const int style=automatic.mComposition.generationStyle;
        if(style!=32&&style!=33)serialized=false;
        ++distribution[automatic.mPattern.intent][style==33?1:0];
        if(automatic.currentSongData().find(";engine=33;")==std::string::npos||
           automatic.currentSongData().find(";genstyle=")==std::string::npos)serialized=false;
        if(i<=128) {
            Engine a,b;a.prepare(48000);b.prepare(48000);a.mForcedGenerationStyle=32;b.mForcedGenerationStyle=33;a.reset(seed);b.reset(seed);
            ensembleSame=ensembleSame&&supportCount(a.mComposition)==supportCount(b.mComposition)&&
                a.mCurrentCandidateIndex==b.mCurrentCandidateIndex&&a.mPattern.intent==b.mPattern.intent;
        }
    }
    require(serialized,"engine 33 recipes serialize a valid generation style");
    bool balanced=true;for(int intent=0;intent<4;++intent){
        const int total=distribution[intent][0]+distribution[intent][1];
        balanced=balanced&&total>150&&distribution[intent][0]>total/3&&distribution[intent][1]>total/3;
        std::cout<<"INFO intent="<<intent<<" v32="<<distribution[intent][0]<<" v33="<<distribution[intent][1]<<'\n';
    }
    require(balanced,"both generation styles remain substantial in every tempo intent");
    require(ensembleSame,"generation style does not increase support-count or change candidate selection");

    int referenceCompared=0;
    require(v32ReferencePreserved(referenceCompared),"non-slow pre33 preserves the pre-v33 foreground generator");
    std::cout<<"INFO v32_reference_compared="<<referenceCompared<<'\n';

    const auto slow32=boundarySurvey(32,0),slow33=boundarySurvey(33,0);
    require(slow32.seeds==48&&slow32.eligible>3000&&slow32.overOctave==0&&slow32.maxLeap<=12,
        "pre33 slow has the shared cross-bar continuity repair");
    require(slow33.seeds==48&&slow33.eligible>3000&&slow33.overOctave==0&&slow33.maxLeap<=12,
        "33+ slow has the shared cross-bar continuity repair");
    std::cout<<"INFO slow_boundaries v32="<<slow32.eligible<<"/max"<<slow32.maxLeap
             <<" v33="<<slow33.eligible<<"/max"<<slow33.maxLeap<<'\n';

    bool fasterContinuity=true;
    for(int intent=1;intent<4;++intent){const auto x=boundarySurvey(33,intent,24,128);fasterContinuity=fasterContinuity&&x.overOctave==0&&x.maxLeap<=12;}
    require(fasterContinuity,"33+ carries bounded phrase continuity into relaxed, driving and intense music");

    constexpr uint32_t slowSeed=1013904226u;
    Engine a,b;a.prepare(48000);b.prepare(48000);a.mForcedGenerationStyle=32;b.mForcedGenerationStyle=33;a.reset(slowSeed);b.reset(slowSeed);
    require(a.mPattern.intent==0&&b.mPattern.intent==0&&terminalShapeCount(a)==1&&terminalShapeCount(b)>=5,
        "pre33 slow and 33+ slow remain formally distinct");
    require(foregroundSignature(a)!=foregroundSignature(b),"same-seed slow foreground differs between pre33 and 33+");

    double motion32=0,motion33=0;int nonworse=0;
    for(int i=1;i<=32;++i){const uint32_t seed=static_cast<uint32_t>(i)*2654435761u;const double x=harmonyMotion(seed,32),y=harmonyMotion(seed,33);motion32+=x;motion33+=y;if(y<=x)++nonworse;}
    motion32/=32;motion33/=32;
    require(motion33<motion32&&nonworse>=22,"33+ harmony reduces average chord-voice travel without extra voices");
    std::cout<<"INFO harmony_motion v32="<<motion32<<" v33="<<motion33<<" nonworse="<<nonworse<<"/32\n";

    Engine autoSeed;autoSeed.prepare(48000);autoSeed.reset(3668339987u);const int expected=autoSeed.mComposition.generationStyle;
    Engine bare;bare.prepare(48000);require(bare.loadSongData("technomatic2105-v1;seed=3668339987;seconds=180;edited=0")&&bare.mComposition.generationStyle==expected,
        "bare seed loading reproduces deterministic 33+ style selection");
    Engine old;old.prepare(48000);require(old.loadSongData("technomatic2105-v1;seed=3668339987;seconds=180;edited=0;engine=30;cand=0")&&old.mComposition.generationStyle==32,
        "pre-v33 complete recipes remain pinned to pre33");

    std::cout<<(ok?"PASS ":"FAIL ")<<"v0.30.3 focused checks="<<checks<<'\n';
    return ok?0:1;
}
