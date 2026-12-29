#pragma once
#include "Model.h"
#include <cstring>
#include <unordered_set>
#include <type_traits>

namespace ewbs::blood::replay {
// Stable, allowlisted art identifiers. Never accept a template name or pointer from a replay.
constexpr uint32_t kScorch=1,kPoolFirst=2,kPoolLast=14,kSplatFirst=15,kSplatLast=22,
                   kStreakFirst=23,kStreakLast=26,kFootFirst=27,kFootLast=30;
constexpr bool IsPool(uint32_t art) { return art>=kScorch && art<=kPoolLast; }
constexpr bool KnownArt(uint32_t art) { return art>=kScorch && art<=kFootLast; }
struct Placement { uint32_t art=0; float yaw=0,scale=0; };
struct Mark {
    uint32_t id;
    int32_t startMs,stopMs; // -1 = no premature freeze
    uint32_t art;
    Vec3 ground;
    float yaw,initial,target,seconds;
};
static_assert(sizeof(Mark)==44 && std::is_trivially_copyable<Mark>::value,"fixed replay record");
constexpr uint32_t kVersion=1,kMaxMarks=256;
constexpr int32_t kMaxTime=7*24*60*60*1000;
inline bool Valid(const Mark& m) {
    const auto coord=[](float x){return std::isfinite(x)&&std::fabs(x)<=100000.f;};
    return m.id>0 && m.id<0xfffffff0u && KnownArt(m.art) &&
        m.startMs>=0 && m.startMs<=kMaxTime && (m.stopMs==-1||(m.stopMs>=m.startMs&&m.stopMs<=kMaxTime)) &&
        coord(m.ground.x)&&coord(m.ground.y)&&coord(m.ground.z)&&
        std::isfinite(m.yaw)&&std::fabs(m.yaw)<=6.284f &&
        std::isfinite(m.initial)&&m.initial>=.025f&&m.initial<=1.f &&
        std::isfinite(m.target)&&m.target>=m.initial&&m.target<=1.f &&
        std::isfinite(m.seconds)&& (IsPool(m.art)?m.seconds>=.1f&&m.seconds<=60.f:
            m.seconds==0.f&&m.target==m.initial&&m.stopMs==-1);
}
inline float ScaleAt(const Mark& m,int32_t now) {
    if(!IsPool(m.art)) return m.initial;
    const int32_t t=m.stopMs>=0?std::min(now,m.stopMs):now;
    return PoolScale(float(std::max(0,t-m.startMs))*.001f,m.seconds,m.target,m.initial);
}
// Windows/x64 replay format: 8-byte header followed by fixed-size POD records (no padding/pointers).
inline std::vector<uint8_t> Encode(const std::vector<Mark>& marks) {
    if(marks.empty()||marks.size()>kMaxMarks) return {};
    uint32_t header[2]={kVersion,static_cast<uint32_t>(marks.size())};
    std::vector<uint8_t> bytes(sizeof(header)+marks.size()*sizeof(Mark));
    std::memcpy(bytes.data(),header,sizeof(header));
    std::memcpy(bytes.data()+sizeof(header),marks.data(),marks.size()*sizeof(Mark));
    return bytes;
}
inline bool Decode(const void* data,size_t size,std::vector<Mark>& out) {
    out.clear();
    if(!data||size<8) return false;
    uint32_t header[2]; std::memcpy(header,data,8);
    if(header[0]!=kVersion||header[1]>kMaxMarks||size!=8+size_t(header[1])*sizeof(Mark)) return false;
    std::vector<Mark> temp(header[1]);
    if(!temp.empty()) std::memcpy(temp.data(),static_cast<const uint8_t*>(data)+8,temp.size()*sizeof(Mark));
    std::unordered_set<uint32_t> ids;
    int32_t prev=-1;
    for(const auto& m:temp) {
        if(!Valid(m)||m.startMs<prev||!ids.insert(m.id).second) return false;
        prev=m.startMs;
    }
    out.swap(temp); return true;
}
}
