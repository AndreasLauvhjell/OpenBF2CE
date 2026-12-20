// [INFERRED] Private source placement. ELF 0834C160..0834CC89, read in full.
namespace arithmetic=ik_projection_arithmetic;
const int boneIndex=handle.m_boneIndex;
hfe::Mat4& start=m_transforms[boneIndex-3];
hfe::Mat4& middle=m_transforms[boneIndex-2];
hfe::Mat4& end=m_transforms[boneIndex-1];
hfe::Mat4& driven=m_transforms[boneIndex];
hfe::Vec3 current;
if(handle.m_effectorBoneIndex==boneIndex)
{
    driven.mult(m_bones[boneIndex].m_transform,end);
    current={bf2x87::store(bf2x87::wide(driven.m[12])),driven.m[13],driven.m[14]};
}
else
{
    driven.mult(m_bones[boneIndex].m_transform,end);
    hfe::Mat4& child=m_transforms[boneIndex+1];
    child.mult(m_bones[boneIndex+1].m_transform,driven);
    current={bf2x87::store(bf2x87::wide(child.m[12])),child.m[13],child.m[14]};
}
const hfe::Vec3& startPosition=*reinterpret_cast<const hfe::Vec3*>(&start.m[12]);
const hfe::Vec3& middlePosition=*reinterpret_cast<const hfe::Vec3*>(&middle.m[12]);
const hfe::Vec3& endPosition=*reinterpret_cast<const hfe::Vec3*>(&end.m[12]);
const hfe::Vec3& handlePosition=*reinterpret_cast<const hfe::Vec3*>(&handle.m_transform.m[12]);
const auto projected=arithmetic::project(startPosition,middlePosition,endPosition,handlePosition,current);
hfe::Mat4 startRotation=hfe::Mat4::getIdentity(),bendRotation=hfe::Mat4::getIdentity();
maya::applyIK2BoneSolver(handle.m_target,startPosition,middlePosition,projected.effector,projected.handle,startRotation,bendRotation);
hfe::Mat4 previous=arithmetic::matrixCopy(start);start.rotMult(previous,startRotation);
previous=arithmetic::matrixCopy(middle);middle.rotMult(previous,bendRotation);
previous=arithmetic::matrixCopy(middle);middle.rotMult(previous,startRotation);
arithmetic::translation(middle,m_bones[boneIndex-2].m_transform,start);
previous=arithmetic::matrixCopy(end);end.rotMult(previous,bendRotation);
previous=arithmetic::matrixCopy(end);end.rotMult(previous,bendRotation);
previous=arithmetic::matrixCopy(end);end.rotMult(previous,startRotation);
arithmetic::translation(end,m_bones[boneIndex-1].m_transform,middle);
const int returned=handle.m_effectorBoneIndex;
if(returned!=handle.m_boneIndex)driven.mult(m_bones[boneIndex].m_transform,end);
m_transforms[handle.m_effectorBoneIndex]=arithmetic::matrixCopy(handle.m_transform);
return returned;
