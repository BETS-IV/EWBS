#pragma once
#include <cstdint>
// Plain synchronous ABI: data copied by the consumer; no engine pointers retained.
namespace ewbs::death {
inline constexpr char kInterface[]="ewbs.deathpose.v2";
inline constexpr int kMaxNodes=64,kMaxPlanes=16;
struct Plane { float x,y,z,d; }; // unit normal, outside if dot(n,p)>=d
struct Pose {
    uint32_t size,id;
    int32_t timeMs,count;
    int32_t settled,clearFloor,visible;
    int32_t parent[kMaxNodes];
    char names[kMaxNodes][48];
    int32_t planeCount;
    Plane planes[kMaxPlanes]; // static contacts, first plane is floor
    float world[kMaxNodes][12]; // row-major 3x4, Y-up, world space
};
struct Bridge {
    uint32_t size;
    int (*wantsFallback)(); // nonzero only if there are events to restore
    int (*hasEvent)(uint32_t id,int32_t timeMs);
    int (*apply)(Pose* pose); // 1 = use returned world matrices; 0 = original ragdoll
};
}
