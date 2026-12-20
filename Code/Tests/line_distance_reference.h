// [TEMP] [CHOSEN, not recovered] Original-instruction numeric reference.
#pragma once
#include "../BF2/Math/Vec3.h"
#include "../BF2/Math/Mat4.h"
namespace line_distance_reference {
struct Result {long double distance;float first,second;};
Result evaluate(const dice::hfe::Vec3&,const dice::hfe::Vec3&,
                const dice::hfe::Vec3&,const dice::hfe::Vec3&);
struct CapsuleResult {int count;float times[2];};
using Basis = void (*)(dice::hfe::Vec3&,dice::hfe::Vec3&,dice::hfe::Vec3&,bool);
CapsuleResult capsule(const dice::hfe::Vec3&,const dice::hfe::Vec3&,
                      const dice::hfe::Vec3&,const dice::hfe::Vec3&,float,Basis);
struct BasisResult {int code;dice::hfe::Vec3 vectors[3];};
BasisResult orthonormalBasis(const dice::hfe::Vec3 (&)[3],unsigned,unsigned,unsigned);
// The three vectors may alias rows of the output matrix.
dice::hfe::Mat4 lookAt(const dice::hfe::Mat4&,const dice::hfe::Vec3 (&)[3],int,int,int);
}
