// [CHOSEN, not recovered] openbf2.gfx.particleFast: the sorted and the additive sprites with less work of the processor. The picture is the same. Included inside the manager's anonymous namespace.
//
// - The sort moves keys and not the particles, which lie all over the pool.
// - The six vertices of a picture are written with SSE2.
// - Fewer draws. The original game cuts the draw wherever the texture changes on the way from far to near, so two clouds at the same distance cost a draw for nearly every picture. The order only counts
//   where pictures lie over each other on the screen. A picture may go into an earlier draw with its texture if it touches nothing in the draws between. Whether it does is looked up in a grid of
//   32 x 16 squares over the screen, always on the safe side.
// - The order of additive pictures never counts, so their groups are put together by texture.
// The one exception: the realistic shaders of 2026 let the air of rotors push the pictures aside. Two pictures that touch only because of that can lie in the other order.

struct PsmSortKey { unsigned int key; unsigned int index; };

// Ascending and stable, as psmSortParticles. `keyOffset`: a float that is never below zero, or its bits.
static void psmSortFast(unsigned char** table, unsigned int count, unsigned int keyOffset)
{
    static std::vector<PsmSortKey> keys, other;         // used again: no memory for each frame
    static std::vector<unsigned char*> pointers;
    if (count < 2)
        return;
    if (keys.size() < count) { keys.resize(count); other.resize(count); pointers.resize(count); }
    static unsigned int places[3][2048];
    ::memset(places, 0, sizeof(places));
    for (unsigned int i = 0; i < count; ++i)
    {
        const unsigned int key = psmDrawField<unsigned int>(table[i], keyOffset);
        keys[i].key = key;
        keys[i].index = i;
        pointers[i] = table[i];
        ++places[0][key & 2047u];
        ++places[1][(key >> 11) & 2047u];
        ++places[2][key >> 22];
    }
    PsmSortKey* from = keys.data();
    PsmSortKey* to = other.data();
    for (unsigned int pass = 0; pass < 3; ++pass)
    {
        const unsigned int shift = 11u * pass;
        if (places[pass][(from[0].key >> shift) & 2047u] == count)
            continue;                                   // all keys are equal here
        unsigned int sum = 0;
        for (unsigned int i = 0; i < 2048; ++i) { const unsigned int n = places[pass][i]; places[pass][i] = sum; sum += n; }
        for (unsigned int i = 0; i < count; ++i)
            to[places[pass][(from[i].key >> shift) & 2047u]++] = from[i];
        PsmSortKey* const swap = from; from = to; to = swap;
    }
    for (unsigned int i = 0; i < count; ++i)
        table[i] = pointers[from[i].index];
}

#if defined(PSM_SSE2)
// The bytes of psmWriteParticleVertices.
static void psmWriteParticleVerticesFast(unsigned char* renderer, unsigned char* particle, unsigned char* output, float slice = 0.0f)
{
    const float size = psmDrawField<float>(particle, 0xC);
    float minimumSize = psmDrawField<float>(particle, 8);
    if (size < minimumSize) minimumSize = size;
    const float index = static_cast<float>(static_cast<signed char>(psmSpriteField<unsigned char*>(renderer, 0x1DC0)[psmDrawField<unsigned short>(particle, 4)])) + slice;
    const __m128 first = _mm_loadu_ps(&psmDrawField<float>(particle, 0x18));
    const __m128 second = _mm_move_ss(_mm_loadu_ps(&psmDrawField<float>(particle, 0x24)), _mm_set_ss(index));
    const float left = -1.0f - psmDrawField<float>(particle, 0x34), right = 1.0f - psmDrawField<float>(particle, 0x34);
    const float top = 1.0f - psmDrawField<float>(particle, 0x38), bottom = -1.0f - psmDrawField<float>(particle, 0x38);
    const __m128 packed = _mm_castsi128_ps(_mm_cvtsi32_si128(psmDrawField<int>(particle, 0x10)));
    const __m128 above = _mm_movelh_ps(_mm_setzero_ps(), _mm_unpacklo_ps(_mm_set_ss(size), packed));
    const __m128 below = _mm_movelh_ps(_mm_setzero_ps(), _mm_unpacklo_ps(_mm_set_ss(minimumSize), packed));
    const __m128 third[4] = {
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(left), _mm_set_ss(top)), above, _MM_SHUFFLE(3, 2, 1, 0)),
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(right), _mm_set_ss(top)), above, _MM_SHUFFLE(3, 2, 1, 0)),
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(left), _mm_set_ss(bottom)), below, _MM_SHUFFLE(3, 2, 1, 0)),
        _mm_shuffle_ps(_mm_unpacklo_ps(_mm_set_ss(right), _mm_set_ss(bottom)), below, _MM_SHUFFLE(3, 2, 1, 0)) };
    const __m128i turn = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(particle + 0x3C));
    const int frames = psmDrawField<int>(particle, 0x44);
    const __m128i fourth[4] = {
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, 0x7FFF8000, frames)),
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, 0x7FFF7FFF, frames)),
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, static_cast<int>(0x80008000u), frames)),
        _mm_unpacklo_epi64(turn, _mm_set_epi32(0, 0, static_cast<int>(0x80007FFFu), frames)) };
    static const unsigned char corners[6] = { 0, 1, 2, 2, 1, 3 };
    for (unsigned int i = 0; i < 6; ++i)
    {
        float* const vertex = reinterpret_cast<float*>(output + i * 64);
        _mm_storeu_ps(vertex, first);
        _mm_storeu_ps(vertex + 4, second);
        _mm_storeu_ps(vertex + 8, third[corners[i]]);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(vertex + 12), fourth[corners[i]]);
    }
}

static void psmParticleSoon(const void* particle) { _mm_prefetch(static_cast<const char*>(particle), _MM_HINT_T0); _mm_prefetch(static_cast<const char*>(particle) + 64, _MM_HINT_T0); }
#else
static void psmWriteParticleVerticesFast(unsigned char* renderer, unsigned char* particle, unsigned char* output, float slice = 0.0f) { psmWriteParticleVertices(renderer, particle, output, slice); }
static void psmParticleSoon(const void*) {}
#endif

enum { PsmGridAcross = 32, PsmGridDown = 16, PsmLookBack = 24 };
enum { PsmSlices = 16, PsmLeastForLayers = 48 };          // openbf2.gfx.smokeLayers: as in OpenBF2_SmokeLayers.hlsli; with fewer pictures the measurement costs more than it saves

struct PsmGridBox { int left, right, top, bottom; };    // squares, the last one included. right < left: not on the screen

// The squares a picture can touch. The size is worked out as in vsParticle (Particles.fx), from the seven Vec4 of the template.
static PsmGridBox psmParticleBox(unsigned char* renderer, unsigned char* particle, const float* parameters)
{
    const PsmGridBox everywhere = { 0, PsmGridAcross - 1, 0, PsmGridDown - 1 };
    const float* const at = &psmDrawField<float>(particle, 0x18);
    const float* const view = psmSpriteField<Mat4>(renderer, 0x1C58).m;
    const float* const projection = psmSpriteField<Mat4>(renderer, 0x1CD8).m;
    const float x = at[0] * view[0] + at[1] * view[4] + at[2] * view[8] + view[12];
    const float y = at[0] * view[1] + at[1] * view[5] + at[2] * view[9] + view[13];
    const float z = at[0] * view[2] + at[1] * view[6] + at[2] * view[10] + view[14];
    const float w = z * projection[11] + projection[15];
    if (!(w > 0.01f))
        return everywhere;
    const float t = psmDrawField<float>(particle, 0x24);
    const float* const graph = parameters + 24;
    float part = ((graph[0] * t + graph[1]) * t + graph[2]) * t + graph[3];
    if (!(part < 1.0f)) part = 1.0f;
    const float size = std::fabs(part * parameters[3] + psmDrawField<float>(particle, 0x28)) * 1.001f;
    const float halfX = size * (1.0f + std::fabs(psmDrawField<float>(particle, 0x34)));
    const float halfY = size * (1.0f + std::fabs(psmDrawField<float>(particle, 0x38)));
    const float scaleX = 0.5f * PsmGridAcross / w, scaleY = 0.5f * PsmGridDown / w;
    const float middleX = (x * projection[0] + z * projection[8] + projection[12]) * scaleX + 0.5f * PsmGridAcross;
    const float middleY = (y * projection[5] + z * projection[9] + projection[13]) * scaleY + 0.5f * PsmGridDown;
    const float sideX = halfX * std::fabs(projection[0]) * scaleX + 0.01f, sideY = halfY * std::fabs(projection[5]) * scaleY + 0.01f;
    const float left = middleX - sideX, right = middleX + sideX, bottom = middleY - sideY, top = middleY + sideY;
    if (!(right - left < 1.0e6f) || !(top - bottom < 1.0e6f))
        return everywhere;                              // not a number, or far too large
    if (right < 0.0f || left >= PsmGridAcross || top < 0.0f || bottom >= PsmGridDown)
    {
        const PsmGridBox nowhere = { 0, -1, 0, -1 };
        return nowhere;
    }
    const PsmGridBox box = { left > 0.0f ? static_cast<int>(left) : 0, right < PsmGridAcross ? static_cast<int>(right) : PsmGridAcross - 1,
                             bottom > 0.0f ? static_cast<int>(bottom) : 0, top < PsmGridDown ? static_cast<int>(top) : PsmGridDown - 1 };
    return box;
}

struct PsmTextureGroup
{
    void* texture;
    int first, last;                                    // places in the segment, linked by psmNext
    unsigned int count;
    unsigned int squares[PsmGridDown];
};

#include "ParticleRendererCorners.inl"                  // openbf2.gfx.smokeCorners

// Sorts the particles begin..end (in the order from far to near) into draws. `next` links the particles of one draw.
static void psmGroupByTexture(unsigned char* renderer, unsigned char** farthest, unsigned int count, std::vector<PsmTextureGroup>& groups, std::vector<int>& next)
{
    const unsigned char* const mapping = psmSpriteField<unsigned char*>(renderer, 0x1DC0);
    const unsigned char* const parameters = psmSpriteField<unsigned char*>(renderer, 0x1DC8);
    groups.clear();
    next.assign(count, -1);
    for (unsigned int i = 0; i < count; ++i)
    {
        if (i + 4 < count) psmParticleSoon(farthest[-static_cast<int>(i) - 4]);
        unsigned char* const particle = *(farthest - i);
        void* const texture = psmRecordPointer<void*>(particle, 0);
        const PsmGridBox box = psmParticleBox(renderer, particle,
            reinterpret_cast<const float*>(parameters + 112u * mapping[psmDrawField<unsigned short>(particle, 4)]));
        const unsigned int row = box.right < box.left ? 0u : (0xFFFFFFFFu >> (31 - (box.right - box.left))) << box.left;
        PsmTextureGroup* place = 0;
        for (std::size_t back = 0; back < groups.size() && back < PsmLookBack; ++back)
        {
            PsmTextureGroup& group = groups[groups.size() - 1 - back];
            if (group.texture == texture) { place = &group; break; }
            unsigned int touched = 0;
            for (int y = box.top; y <= box.bottom; ++y) touched |= group.squares[y] & row;
            if (touched) break;
        }
        if (!place)
        {
            groups.push_back(PsmTextureGroup());
            place = &groups.back();
            place->texture = texture;
            place->first = static_cast<int>(i);
        }
        else
            next[place->last] = static_cast<int>(i);
        place->last = static_cast<int>(i);
        ++place->count;
        for (int y = box.top; y <= box.bottom; ++y) place->squares[y] |= row;
    }
}

// Draws the sorted sprites of the prepared view, from far to near, with the technique that is set at the first draw (`technique`, 0 = the usual one). `layers`: the slice of each picture goes to the
// vertex shader (OpenBF2_SmokeLayers.hlsli). `cut`: without the empty corners of the pictures. `numbered`: the vertex shader gets the number of each picture from the farthest on (OpenBF2_SmokeLightMap.hlsli).
static bool psmDrawSortedBatches(unsigned char* renderer, unsigned int count, const std::string* technique, bool layers, bool cut = false, bool numbered = false)
{
    static std::vector<PsmTextureGroup> groups;         // used again: no memory for each frame
    static std::vector<int> next;
    unsigned char** const farthest = psmSpriteField<unsigned char**>(renderer, 0x18) + psmSpriteField<int>(renderer, 4);
    void* const effect = psmSpriteField<void*>(renderer, 0x1DD0);
    void* const buffer = psmSpriteField<void*>(renderer, 0x1DCC);
    void* texture = 0;
    bool begun = false;
    for (unsigned int done = 0; done < count;)
    {
        const unsigned int end = psmBatchSortedParticles(renderer, done, count);
        psmGroupByTexture(renderer, farthest - done, end - done, groups, next);
        if (!begun)
        {
            texture = groups[0].texture;
            psmSortedParticleTexture(renderer, texture);
            if (technique) dx9rend::effectSetTechniqueByName(effect, *technique);
            else psmParticleTechnique(renderer, false);
            dx9rend::effectBegin(effect);
            dx9rend::effectBeginPass(effect, 0);
        }
        const unsigned int vertices = cut ? psmCutPictures(renderer, farthest - done, end - done) : (end - done) * 6;
        unsigned char* output = psmLockParticleVertices(renderer, vertices, !begun);
        begun = true;
        if (!output) { psmParticleDrawDebug(668, "Failed to lock"); return false; }
        for (PsmTextureGroup& group : groups)
        {
            unsigned char* const start = output;
            for (int i = group.first; i >= 0; i = next[i])
            {
                if (next[i] >= 0) psmParticleSoon(farthest[-static_cast<int>(done) - next[i]]);
                const unsigned int nearer = count - 1u - done - static_cast<unsigned int>(i);      // so many pictures are nearer
                const float slice = numbered ? 16.0f * static_cast<float>(done + static_cast<unsigned int>(i)) : layers ? 16.0f * static_cast<float>(nearer * PsmSlices / count) : 0.0f;
                unsigned char* const particle = farthest[-static_cast<int>(done) - i];
                if (cut)
                    output += psmWriteCutPicture(renderer, particle, g_psmCuts[i], output, slice);
                else
                {
                    psmWriteParticleVerticesFast(renderer, particle, output, slice);
                    output += 6 * 64;
                }
            }
            group.count = static_cast<unsigned int>(output - start) / 64;       // from here on: vertices
        }
        dx9rend::vertexBufferUnlock(buffer);
        for (const PsmTextureGroup& group : groups)
        {
            if (group.texture != texture)
            {
                texture = group.texture;
                psmSortedParticleTexture(renderer, texture);
            }
            psmCountParticleDraw(0);
            psmSubmitParticleVertices(renderer, group.count);
        }
        done = end;
    }
    dx9rend::effectEnd(effect);
    return true;
}

// openbf2.gfx.smokeLayers, before the usual draw: how thick the smoke is, and from which slice on nobody sees the pictures.
static bool psmMeasureLayers(unsigned char* renderer, unsigned int count)
{
    static const std::string measure("SmokeLayersMeasure"), find("SmokeLayersFind");
    void* const effect = psmSpriteField<void*>(renderer, 0x1DD0);
    if (count < PsmLeastForLayers || reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_shaderQuality != 3 || !g_psmLayers.numbers || !g_psmLayers.map
        || !particles::layers().load(std::memory_order_relaxed) || !dx9rend::effectHasTechnique(effect, measure))
        return false;
    dx9rend::smokeLayersMeasure(g_psmLayers);
    if (psmDrawSortedBatches(renderer, count, &measure, true))
    {
        dx9rend::smokeLayersFind(g_psmLayers);
        dx9rend::effectSetTechniqueByName(effect, find);
        dx9rend::effectBegin(effect);
        dx9rend::effectBeginPass(effect, 0);
        dx9rend::rendererDrawPrimitive(2, 4, psmSpriteField<unsigned int>(renderer, 0x5E14) - 6);     // the six vertices of the last picture
        dx9rend::effectEnd(effect);
    }
    dx9rend::smokeLayersUse(g_psmLayers);
    return true;
}

// openbf2.gfx.smokeLightMap, before the usual draw: the light of each picture into its own square. Returns the texels of a square, 0 = the usual draw works out the light itself.
static unsigned int psmWriteLightMap(unsigned char* renderer, unsigned int count)
{
    static const std::string write("SmokeLightWrite");
    void* const effect = psmSpriteField<void*>(renderer, 0x1DD0);
    void* const buffer = psmSpriteField<void*>(renderer, 0x1DCC);
    if (!particles::lightMap().load(std::memory_order_relaxed) || reinterpret_cast<ParticleSystemManager*>(g_ParticleSystemManager)->m_shaderQuality != 3 || !g_psmLayers.numbers || !g_psmLayers.map
        || !dx9rend::effectHasTechnique(effect, write))
        return 0;
    // Its light is that of smokeLightFast 2. The light pictures of sixWaySmoke change it from pixel to pixel.
    if (::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeLightFast) < 2 || ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::sixWaySmoke))
        return 0;
    const unsigned int square = dx9rend::smokeLightMapSquare(count);
    if (!square)
        return 0;
    unsigned char** const farthest = psmSpriteField<unsigned char**>(renderer, 0x18) + psmSpriteField<int>(renderer, 4);
    dx9rend::smokeLightMapWrite(g_psmLayers, square);
    bool whole = true;
    for (unsigned int done = 0; done < count && whole;)
    {
        const unsigned int end = psmBatchSortedParticles(renderer, done, count);
        if (!done)
        {
            dx9rend::effectSetTechniqueByName(effect, write);
            dx9rend::effectBegin(effect);
            dx9rend::effectBeginPass(effect, 0);
        }
        const unsigned int vertices = (end - done) * 6;
        unsigned char* output = psmLockParticleVertices(renderer, vertices, !done);
        whole = output != 0;
        if (!whole)
            break;
        for (unsigned int i = done; i < end; ++i, output += 6 * 64)
        {
            if (i + 4 < end) psmParticleSoon(farthest[-static_cast<int>(i) - 4]);
            psmWriteParticleVerticesFast(renderer, farthest[-static_cast<int>(i)], output, 16.0f * static_cast<float>(i));
        }
        dx9rend::vertexBufferUnlock(buffer);
        psmSubmitParticleVertices(renderer, vertices);
        done = end;
    }
    dx9rend::effectEnd(effect);
    dx9rend::smokeLightMapUse(g_psmLayers, square);
    if (whole)
        return square;
    dx9rend::smokeLayersEnd(g_psmLayers);
    return 0;
}

// One line in the log each time a switch for smoke begins or ends to have an effect, or a reason why it has none. Otherwise shaders that do not know the switch look like a switch without a gain.
static void psmTellSmoke(bool additive, bool lit)
{
    static int toldCorners = 0, toldLight = 0;          // 0 = off, 1 = works, 2 = the shaders do not know it
    if (additive)
        return;
    const int cornersNow = !particles::corners().load(std::memory_order_relaxed) ? 0 : psmMayCut() ? 1 : 2, lightNow = !particles::lightMap().load(std::memory_order_relaxed) ? 0 : lit ? 1 : 2;
    if (cornersNow != toldCorners)
        ::renddx9abi::logf("[smoke] smokeCorners: %s", cornersNow == 1 ? "works" : cornersNow ? "on, but the shaders of this level do not know it" : "off");
    if (lightNow != toldLight)
        ::renddx9abi::logf("[smoke] smokeLightMap: %s", lightNow == 1 ? "works" : lightNow ? "on, but not used: it needs the realistic shaders of 2026, high effects quality and smokeLightFast 2, without sixWaySmoke" : "off");
    toldCorners = cornersNow;
    toldLight = lightNow;
}

// All sorted sprites of the prepared view. Only while the blend mode cannot change between them (m_forceSortedParticleType off).
static bool psmDrawSortedParticlesFast(unsigned char* renderer)
{
    unsigned int& remaining = psmSpriteField<unsigned int>(renderer, 0x1C38);
    const int startIndex = psmSpriteField<int>(renderer, 4);
    const unsigned int count = remaining;
    const bool additive = psmDrawField<unsigned short>(psmSpriteField<unsigned char**>(renderer, 0x18)[startIndex], 0x90) != 0;
    static const std::string useLight("SmokeLightUse");
    const bool lit = !additive && psmWriteLightMap(renderer, count) != 0;
    const bool layers = !additive && !lit && psmMeasureLayers(renderer, count);
    psmTellSmoke(additive, lit);
    psmParticleBlend(additive);
    if (!psmDrawSortedBatches(renderer, count, lit ? &useLight : 0, layers, !additive && psmMayCut(), lit))
        return false;
    if (layers || lit)
        dx9rend::smokeLayersEnd(g_psmLayers);
    psmSpriteField<unsigned int>(renderer, 0x1C2C) += count;
    remaining = 0;
    psmSpriteField<int>(renderer, 4) = startIndex - static_cast<int>(count);
    return true;
}

// Additive pictures add up, in any order: the groups with one texture come together, in the order in which the textures first appear.
// A list with an empty group (after a draw of only the far part, at water) stays as it is: the original draws nothing if such a group is the first.
static void psmGroupAdditive(PsmDrawGroup* groups, unsigned int count)
{
    for (unsigned int i = 0; i < count; ++i)
        if (!groups[i].count) return;
    for (unsigned int begin = 0; begin < count;)
    {
        void* const texture = psmParticleDescriptorTexture(psmInstanceA<unsigned char*>(groups[begin].instance, 0x2C));
        unsigned int place = begin + 1;
        for (unsigned int i = place; i < count; ++i)
            if (psmParticleDescriptorTexture(psmInstanceA<unsigned char*>(groups[i].instance, 0x2C)) == texture)
            {
                const PsmDrawGroup keep = groups[i];
                for (unsigned int j = i; j > place; --j) groups[j] = groups[j - 1];
                groups[place++] = keep;
            }
        begin = place;
    }
}
