// OpenBF2 culling on the graphics card: which things are in the picture. Own code. Compute shader, profile cs_5_0, two entries:
//
//   csCullDraws      one draw per thing. The number of instances of its draw becomes 0 when the thing is outside the picture. The order of the draws stays, so this is also right for
//                    things where the order matters.
//   csCullInstances  many equal things in one draw. The numbers of the things that are in the picture are written one after the other to OBF2Visible, from `firstInstance` of the draw on, and
//                    the draw gets their count. The processor sets instanceCount to 0 before. The order within one draw changes from picture to picture: only for solid things.
//
// The data and the same test for the processor: Geom/EnhancedCull.h. Change both together. The test knows the six sides of the picture and the farthest distance of each thing. Things that hide
// behind a house still count as visible: that needs a depth pyramid, later.
// One group per 64 things: Dispatch((count + 63) / 64, 1, 1).
// NOT RUN YET: no code calls it.

ByteAddressBuffer   OBF2CullObjects : register(t0);    // per thing 48 bytes: center, radius | half size of the box, farthest distance | draw, instance, 0, 0
ByteAddressBuffer   OBF2CullView    : register(t1);    // 112 bytes: six planes, position of the camera
RWByteAddressBuffer OBF2Arguments   : register(u0);    // per draw 20 bytes: indexCount, instanceCount, firstIndex, baseVertex, firstInstance
RWByteAddressBuffer OBF2Visible     : register(u1);    // csCullInstances: per instance 4 bytes, `instance` of the thing

cbuffer OBF2Cull : register(b0)
{
	uint OBF2CullCount;      // things in this dispatch
	uint OBF2CullFirst;      // the first one
	uint2 OBF2CullUnused;
};

bool obf2InPicture(float4 ball, float4 box)
{
	bool isBox = box.x + box.y + box.z > 0.0;
	if (box.w > 0.0 && distance(ball.xyz, asfloat(OBF2CullView.Load3(96))) - ball.w > box.w) return false;
	bool inside = true;
	[unroll] for (uint p = 0; p < 6; ++p)
	{
		float4 plane = asfloat(OBF2CullView.Load4(p * 16));
		float reach = isBox ? min(ball.w, dot(abs(plane.xyz), box.xyz)) : ball.w;
		inside = inside && dot(plane.xyz, ball.xyz) + plane.w >= -reach - 0.001 * (1.0 + abs(plane.w) * 0.001);      // a little room for rounding
	}
	return inside;
}

[numthreads(64, 1, 1)]
void csCullDraws(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= OBF2CullCount) return;
	uint at = (OBF2CullFirst + id.x) * 48;
	if (!obf2InPicture(asfloat(OBF2CullObjects.Load4(at)), asfloat(OBF2CullObjects.Load4(at + 16))))
		OBF2Arguments.Store(OBF2CullObjects.Load(at + 32) * 20 + 4, 0);      // a visible thing keeps the number of the processor
}

[numthreads(64, 1, 1)]
void csCullInstances(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= OBF2CullCount) return;
	uint at = (OBF2CullFirst + id.x) * 48;
	if (!obf2InPicture(asfloat(OBF2CullObjects.Load4(at)), asfloat(OBF2CullObjects.Load4(at + 16)))) return;
	uint2 ids = OBF2CullObjects.Load2(at + 32);
	uint slot;
	OBF2Arguments.InterlockedAdd(ids.x * 20 + 4, 1, slot);
	OBF2Visible.Store((OBF2Arguments.Load(ids.x * 20 + 16) + slot) * 4, ids.y);
}
