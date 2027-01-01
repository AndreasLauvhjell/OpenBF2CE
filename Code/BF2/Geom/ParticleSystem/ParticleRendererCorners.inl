// [CHOSEN, not recovered] openbf2.gfx.smokeCorners: a sorted picture as the shape round its smoke instead of a square (RendDX9/SmokeCorners.h). Included by ParticleRendererFast.inl.
//
// - The square of a picture does not turn, only the texture in it does. So the shape of the texture is turned the other way and cut off at the square.
// - Everything the vertex shader makes of a corner is linear from corner to corner, so the values at a place between them are the same as in the square.
// - Only pictures that hide what is behind them (alpha 0 = nothing). Additive pictures show their colour also where alpha is 0.
// - The vertex buffer has 18 vertices for each particle of the level, or 6 if the switch came on after the map was loaded. The nearest pictures, which are the largest, get what is free first.

enum { PsmCutPoints = 12 };                             // eight sides of the shape and four of the square

struct PsmCutPicture { unsigned int count; float points[PsmCutPoints][2]; };    // 0 points: the whole square
static std::vector<PsmCutPicture> g_psmCuts;            // by place in the draw, far to near. Used again: no memory for each frame

static bool psmMayCut()
{
    return particles::corners().load(std::memory_order_relaxed) && reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_shaderQuality != 0       // 0: ParticleShowFill shows the squares
        && (!g_psmLayers.numbers || !g_psmLayers.numbers->getD3DXParam() || (g_psmSmokeCorners && g_psmSmokeCorners->getD3DXParam()));
}

// The side of a picture in pixels, 0 = not in front of the camera. As in vsParticle (Particles.fx).
static float psmPicturePixels(unsigned char* renderer, unsigned char* particle, const float* parameters)
{
    const float* const at = &psmDrawField<float>(particle, 0x18);
    const float* const view = psmSpriteField<Mat4>(renderer, 0x1C58).m;
    const float* const projection = psmSpriteField<Mat4>(renderer, 0x1CD8).m;
    const float w = (at[0] * view[2] + at[1] * view[6] + at[2] * view[10] + view[14]) * projection[11] + projection[15];
    if (!(w > 0.01f))
        return 0.0f;
    const float t = psmDrawField<float>(particle, 0x24);
    const float* const graph = parameters + 24;
    float part = ((graph[0] * t + graph[1]) * t + graph[2]) * t + graph[3];
    if (!(part < 1.0f)) part = 1.0f;
    return std::fabs((part * parameters[3] + psmDrawField<float>(particle, 0x28)) * projection[0]) / w * psmSpriteField<float>(renderer, 0x1D68);
}

// The shape in the axes of the picture, x to the right and y up, cut off at the square. False: it saves too little.
static bool psmCutSquare(const unsigned char* particle, const dx9rend::SmokeShape& shape, PsmCutPicture& cut)
{
    if (!shape.count)
    {
        cut.count = 3;                                  // both cells are empty: one triangle without a size
        ::memset(cut.points, 0, 3 * sizeof(cut.points[0]));
        return true;
    }
    const float sine = reinterpret_cast<const short*>(particle + 0x3C)[0] * (1.4142136f / 32767.0f), cosine = reinterpret_cast<const short*>(particle + 0x3C)[1] * (1.4142136f / 32767.0f);
    float buffers[2][PsmCutPoints + 4][2];
    unsigned int count = shape.count;
    for (unsigned int i = 0; i < count; ++i)
    {
        buffers[0][i][0] = shape.x[i] * cosine - shape.y[i] * sine;
        buffers[0][i][1] = -shape.x[i] * sine - shape.y[i] * cosine;
    }
    unsigned int from = 0;
    for (unsigned int side = 0; side < 4; ++side)       // x <= 1, -x <= 1, y <= 1, -y <= 1
    {
        const unsigned int axis = side >> 1;
        const float sign = side & 1 ? -1.0f : 1.0f;
        unsigned int kept = 0;
        for (unsigned int i = 0; i < count; ++i)
        {
            const float* const a = buffers[from][i];
            const float* const b = buffers[from][i + 1 < count ? i + 1 : 0];
            const float outA = a[axis] * sign - 1.0f, outB = b[axis] * sign - 1.0f;
            if (!(outA > 0.0f)) { buffers[1 - from][kept][0] = a[0]; buffers[1 - from][kept++][1] = a[1]; }
            if ((outA > 0.0f) != (outB > 0.0f))
            {
                const float part = outA / (outA - outB);
                float* const meet = buffers[1 - from][kept++];
                meet[axis] = sign;
                meet[1 - axis] = a[1 - axis] + (b[1 - axis] - a[1 - axis]) * part;
            }
        }
        from = 1 - from;
        count = kept;
        if (count < 3 || count > PsmCutPoints)
            return false;
    }
    float twice = 0.0f;
    for (unsigned int i = 0; i < count; ++i)
    {
        const float* const a = buffers[from][i];
        const float* const b = buffers[from][i + 1 < count ? i + 1 : 0];
        twice += a[0] * b[1] - a[1] * b[0];
    }
    if (!(std::fabs(twice) < 2.0f * 3.76f))             // more than 94 % of the square is left
        return false;
    cut.count = count;
    for (unsigned int i = 0; i < count; ++i)            // round the same way as the square
    {
        const float* const point = buffers[from][twice > 0.0f ? count - 1 - i : i];
        cut.points[i][0] = point[0];
        cut.points[i][1] = point[1];
    }
    return true;
}

// Fills g_psmCuts for the pictures of one draw. Returns the vertices that all of them need.
static unsigned int psmCutPictures(unsigned char* renderer, unsigned char** farthest, unsigned int count)
{
    const unsigned char* const mapping = psmSpriteField<unsigned char*>(renderer, 0x1DC0);
    const unsigned char* const parameters = psmSpriteField<unsigned char*>(renderer, 0x1DC8);
    const unsigned int room = psmSpriteField<unsigned int>(renderer, 0x1DB8);
    if (g_psmCuts.size() < count) g_psmCuts.resize(count);
    unsigned int vertices = count * 6;
    for (unsigned int i = count; i-- > 0;)
    {
        unsigned char* const particle = *(farthest - i);
        PsmCutPicture& cut = g_psmCuts[i];
        cut.count = 0;
        const float* const its = reinterpret_cast<const float*>(parameters + 112u * mapping[psmDrawField<unsigned short>(particle, 4)]);
        dx9rend::SmokeShape shape;
        PsmCutPicture tried;
        if (!dx9rend::smokeCornersFind(psmRecordPointer<const dx9rend::EngineTexture*>(particle, 0), &psmDrawField<short>(particle, 0x40), &psmDrawField<short>(particle, 0x44), its,
                                       psmPicturePixels(renderer, particle, its), shape)
            || !psmCutSquare(particle, shape, tried) || vertices - 6 + (tried.count - 2) * 3 > room)
            continue;
        cut = tried;
        vertices = vertices - 6 + (cut.count - 2) * 3;
    }
    return vertices;
}

// The bytes written.
static unsigned int psmWriteCutPicture(unsigned char* renderer, unsigned char* particle, const PsmCutPicture& cut, unsigned char* output, float slice)
{
    if (!cut.count)
    {
        psmWriteParticleVerticesFast(renderer, particle, output, slice);
        return 6 * 64;
    }
    unsigned char square[6 * 64];                       // the buffer of the card is slow to read
    psmWriteParticleVerticesFast(renderer, particle, square, slice);
    const float above = psmDrawField<float>(square, 0x28), below = psmDrawField<float>(square + 2 * 64, 0x28);
    unsigned char corners[PsmCutPoints][64];
    for (unsigned int i = 0; i < cut.count; ++i)
    {
        const float x = cut.points[i][0], y = cut.points[i][1];
        ::memcpy(corners[i], square, 64);
        psmDrawField<float>(corners[i], 0x20) = x - psmDrawField<float>(particle, 0x34);
        psmDrawField<float>(corners[i], 0x24) = y - psmDrawField<float>(particle, 0x38);
        psmDrawField<float>(corners[i], 0x28) = below + (above - below) * (0.5f + 0.5f * y);
        psmDrawField<short>(corners[i], 0x3C) = static_cast<short>(std::floor(x * 32767.0f + 0.5f));
        psmDrawField<short>(corners[i], 0x3E) = static_cast<short>(std::floor(y * 32767.0f + 0.5f));
    }
    for (unsigned int i = 2; i < cut.count; ++i, output += 3 * 64)
    {
        ::memcpy(output, corners[0], 64);
        ::memcpy(output + 64, corners[i - 1], 64);
        ::memcpy(output + 128, corners[i], 64);
    }
    return (cut.count - 2) * 3 * 64;
}
