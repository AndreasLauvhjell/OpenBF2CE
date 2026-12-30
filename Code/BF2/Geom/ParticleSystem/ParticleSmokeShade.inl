// [CHOSEN, not recovered] Own feature, no part of the original game: the clouds of smoke and dust of this moment, for their shadow (Geom/EnhancedSmokeShade.h). Included by ParticleSystemManager.cpp after
// ParticleFlames.inl, whose helpers it uses. It only reads. It runs after each update of the particles.

const int   kSmokeParts = 6;            // clouds for one particle system: by the age of its pictures, so a column of smoke is cut in pieces from the fire upwards
const float kSmokeCover = 0.40f;        // mean of the alpha of a smoke texture over the whole picture [CHOSEN]
const float kSmokeSize = 0.6f;          // metres, half of a side: smaller pictures are sparks, splinters and drops

struct SmokeKept { const void* kind; unsigned int seen; int count; SmokeCloud cloud[kSmokeParts]; };
static std::unordered_map<const void*, bool> g_psmSmokeKinds;       // template: true = smoke. Empty while no level is loaded
static std::unordered_map<const void*, SmokeKept> g_psmSmokeKept;   // instance: its clouds when it was seen last

static void psmSmokeClear()
{
    g_psmSmokeKinds.clear();
    g_psmSmokeKept.clear();
    enhancedSmokeShadeUpdate(std::vector<SmokeCloud>());
}

static int psmSmokeClouds(IParticleSystemInstance* instance, IParticleSystemTemplateType0* smoke, SmokeCloud (&out)[kSmokeParts])
{
    struct Sum { float mass, place[3], square; } sums[kSmokeParts] = {};
    unsigned char** const pictures = psmInstanceA<unsigned char**>(instance, 0x24);
    const unsigned int count = psmInstanceA<unsigned int>(instance, 0x28);
    if (!count) return 0;
    const Vec3 base = psmRawField<Vec3>(pictures[0], 0x18);         // small numbers, or the squares below lose the metres far from the middle of the map
    const float most = smoke->getParticleMaxSize();
    const Vec4& sizes = smoke->getSizeGraph();
    const Vec4& clear = smoke->getTransparencyGraph();
    for (unsigned int i = 0; i < count; ++i)
    {
        unsigned char* const p = pictures[i];
        Vec3 place = psmRawField<Vec3>(p, 0x18);
        place.x -= base.x; place.y -= base.y; place.z -= base.z;
        const float t = psmRawField<float>(p, 0x24), size = psmFlameGraph(sizes, t) * most + psmRawField<float>(p, 0x28), alpha = (std::min)(psmFlameGraph(clear, t) * psmRawField<float>(p, 0x58), 1.0f);
        if (!(size > kSmokeSize) || !(alpha > 0.0f)) continue;
        const float big = (std::min)((size - kSmokeSize) / kSmokeSize, 1.0f);                       // no jump when a picture grows past the limit
        const float a2 = alpha * alpha;                                                             // below: -log(1 - alpha) over the whole soft picture, also for a picture that hides all in its middle
        const float mass = 4.0f * size * size * kSmokeCover * alpha * (1.0f + alpha / 3.0f + a2 / 6.0f + 0.5f * a2 * a2 * a2) * big;
        const float square = place.x * place.x + place.y * place.y + place.z * place.z + 0.6f * size * size;
        // Each picture counts for the two nearest parts. So it goes from one part to the next without a step.
        const float at = (std::min)((std::max)(t, 0.0f), 1.0f) * kSmokeParts - 0.5f;
        const int low = static_cast<int>(std::floor(at));
        const float share = at - static_cast<float>(low);
        for (int k = 0; k < 2; ++k)
        {
            Sum& s = sums[(std::min)((std::max)(low + k, 0), kSmokeParts - 1)];
            const float m = mass * (k ? share : 1.0f - share);
            s.mass += m; s.square += m * square;
            s.place[0] += m * place.x; s.place[1] += m * place.y; s.place[2] += m * place.z;
        }
    }
    int made = 0;
    for (const Sum& s : sums)
    {
        if (!(s.mass > 0.05f)) continue;
        SmokeCloud c;
        for (int k = 0; k < 3; ++k) c.middle[k] = s.place[k] / s.mass;
        const float spread = s.square / s.mass - (c.middle[0] * c.middle[0] + c.middle[1] * c.middle[1] + c.middle[2] * c.middle[2]);
        c.middle[0] += base.x; c.middle[1] += base.y; c.middle[2] += base.z;
        c.wide = (std::max)(spread / 3.0f, 0.1f);
        c.thick = s.mass;
        out[made++] = c;
    }
    return made;
}

static void psmSmokeGather(ParticleSystemManager* self)
{
    static bool wasWanted = false;
    if (!enhancedSmokeShadeWanted())
    {
        if (wasWanted) psmSmokeClear();
        wasWanted = false;
        return;
    }
    wasWanted = true;
    static std::vector<SmokeCloud> clouds;              // used again: no memory for each frame
    static unsigned int round = 0;
    clouds.clear();
    ++round;
    for (IParticleSystemInstance* const instance : self->m_instances)
    {
        if (!instance || instance->reserved01() != 0) continue;
        if (reinterpret_cast<const unsigned char*>(instance)[8]) continue;                          // drawn with the weapon in the hand
        IParticleSystemTemplate* const kind = instance->getTemplate();
        if (!kind) continue;
        const auto known = g_psmSmokeKinds.find(kind);
        bool smoky;
        if (known != g_psmSmokeKinds.end()) smoky = known->second;
        else
        {
            IParticleSystemTemplateType0* const type = static_cast<IParticleSystemTemplateType0*>(kind);
            smoky = type->getParticleTypeRef() == 0 && !enhancedFlameTexture(type->getTextureName().c_str());        // 1 and 2 add light, they stop none
            g_psmSmokeKinds[kind] = smoky;
        }
        if (!smoky) continue;
        const bool awake = instance->reserved10();      // false: not seen for 60 frames, then no new pictures come (psmType0Emit)
        const auto kept = g_psmSmokeKept.find(instance);
        // A fire behind the player goes on to smoke, and its shadow can lie before the player. So the last clouds that were seen stay until it is seen again.
        if (!awake)
        {
            if (kept == g_psmSmokeKept.end() || kept->second.kind != kind || !instance->reserved05()) continue;
            kept->second.seen = round;
            clouds.insert(clouds.end(), kept->second.cloud, kept->second.cloud + kept->second.count);
            continue;
        }
        if (!psmInstanceA<unsigned int>(instance, 0x28)) continue;
        SmokeCloud now[kSmokeParts];
        const int made = psmSmokeClouds(instance, static_cast<IParticleSystemTemplateType0*>(kind), now);
        if (!made) continue;
        clouds.insert(clouds.end(), now, now + made);
        if (kind->getIsLooping() || !(kind->getEmitTime() > 0.0f))                                  // smoke that ends by itself needs no memory
        {
            SmokeKept& to = kept != g_psmSmokeKept.end() ? kept->second : g_psmSmokeKept[instance];
            to.kind = kind; to.seen = round; to.count = made;
            std::copy(now, now + made, to.cloud);
        }
    }
    for (auto it = g_psmSmokeKept.begin(); it != g_psmSmokeKept.end();)                             // systems that ended: the same address can come back for another one
        if (it->second.seen != round) it = g_psmSmokeKept.erase(it); else ++it;
    enhancedSmokeShadeUpdate(clouds);
}
