// [TEMP] [CHOSEN, not recovered] Compile the production TU with its dedicated flags.
#include "../../BF2/Game/Objects/Game/Engine.cpp"
#include "tracked_friction.h"
namespace retail_seam {
TrackedFrictionResult trackedFrictionState(const TrackedFrictionInput& input)
{
    using namespace dice::hfe::world;
    TrackedFrictionResult output{};
    output.ratio = trackRotationRatio(input.rotationX,input.maxRotationX);
    float sum=input.sum;
    int count=input.count;
    struct Node {
        const TrackedFrictionInput& input;
        TrackedFrictionResult& output;
        float& sum;
        int& count;
        dice::hfe::Vec3 getRotationalSpeed() {
            output.nodeCalls[output.callCount++]=0x64;
            sum=input.reloadedSum; count=input.reloadedCount;
            return {0.0f,input.rotationalSpeedY,0.0f};
        }
        dice::hfe::Vec3 getRotationalAcceleration() {
            output.nodeCalls[output.callCount++]=0xB0;
            return input.acceleration;
        }
        void setRotationalAcceleration(const dice::hfe::Vec3& value) {
            output.nodeCalls[output.callCount++]=0x7C;
            output.acceleration=value;
        }
    } node{input,output,sum,count};
    const auto stored=applyTrackTurn(output.ratio,sum,count,input.speedLimit,
        input.nextInput,node,[&] { return TrackTurnFields{input.turnAcceleration,sum,count}; });
    output.threshold=stored.threshold; output.turn=stored.turn; output.applied=stored.applied;
    return output;
}
bool trackedFriction(const TrackedFrictionInput& input, dice::hfe::Vec3& output)
{
    const auto result=trackedFrictionState(input);
    if (result.applied) output=result.acceleration;
    return result.applied;
}
}
