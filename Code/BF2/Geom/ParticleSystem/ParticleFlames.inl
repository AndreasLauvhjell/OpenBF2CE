// [CHOSEN, not recovered] Own feature, no part of the original game: what the flames of this moment look like, for their light (Geom/EnhancedFlames.h). Included by ParticleSystemManager.cpp, because
// only this file knows the pictures of a particle system. It only reads. It runs after each update of the particles.

// The four numbers of a graph over the life t = 0..1 of a picture: x t^3 + y t^2 + z t + w (vsParticle in Particles.fx)
static float psmFlameGraph(const Vec4& graph, float t)
{
    const float value = ((graph.x * t + graph.y) * t + graph.z) * t + graph.w;
    return value < 1.0f ? value : 1.0f;
}

// Adds one picture. t = its age, 0..1, the rest as in vsParticle and psParticle.
static void psmFlameAdd(FlameSum& sum, const FlameTexture& texture, IParticleSystemTemplateType0* flame, const Vec3& place, float t, float randomSize, float alpha, float intensity, float randomIntensity,
                        int frame, float count)
{
    const float size = psmFlameGraph(flame->getSizeGraph(), t) * flame->getParticleMaxSize() + randomSize;     // half of a side
    const float seen = psmFlameGraph(flame->getTransparencyGraph(), t) * alpha;
    if (!(size > 0.0f) || !(seen > 0.0f)) return;
    const float mix = psmFlameGraph(flame->getColorBlendGraph(), t);
    const Vec3 first = flame->getColor1(), second = flame->getColor2();
    const float colour[3] = { first.x + (second.x - first.x) * mix, first.y + (second.y - first.y) * mix, first.z + (second.z - first.z) * mix };
    const float side = 4.0f * size * size * count, area = side * texture.cover * seen;
    const float now = texture.frames > 1 ? texture.frame[frame % texture.frames] : 1.0f;
    for (int c = 0; c < 3; ++c)
    {
        const float tint = colour[c] * intensity + randomIntensity;
        if (tint > 0.0f) sum.amount[c] += area * now * (std::min)(texture.light[c] / texture.cover * std::pow(tint, 2.2f), 1.0f);     // the picture ends at white
    }
    const double much = area, x = place.x, y = place.y, z = place.z;
    sum.area += much;
    sum.place[0] += much * x; sum.place[1] += much * y; sum.place[2] += much * z;
    sum.spread += much * (x * x + y * y + z * z + 0.7f * size * size);
    const double square[6] = { x * x, y * y, z * z, x * y, x * z, y * z };
    for (int i = 0; i < 6; ++i) sum.square[i] += much * square[i];
}

static std::unordered_map<const void*, const FlameTexture*> g_psmFlameKinds;       // template: its texture, 0 = no flame. Empty while no level is loaded

// The motors of rockets in flight (openbf2.gfx.enhanced.realFlash, Geom/EnhancedRealFlash.h).
static std::unordered_map<const void*, int> g_psmMotorKinds;                       // template: which motor, -1 = none. Empty while no level is loaded
static void psmMotorsGather(ParticleSystemManager* self)
{
    static bool wasWanted = false;
    const bool wanted = enhancedRealFlashWanted();
    if (!wanted && !wasWanted) return;
    wasWanted = wanted;                                 // the first update after "off" still empties the list
    static std::vector<RealMotor> motors;               // used again: no memory for each frame
    motors.clear();
    if (wanted)
        for (IParticleSystemInstance* const instance : self->m_instances)
        {
            IParticleSystemTemplate* const kind = instance ? instance->getTemplate() : 0;
            if (!kind) continue;
            const auto known = g_psmMotorKinds.find(kind);
            const int motor = known != g_psmMotorKinds.end() ? known->second : (g_psmMotorKinds[kind] = enhancedRealFlashMotor(kind->getName().c_str()));
            if (motor < 0 || !instance->reserved05()) continue;                    // it burns as long as it makes new pictures
            const Vec3 place = instance->getPosition();
            motors.push_back(RealMotor{ instance, motor, { place.x, place.y, place.z } });
        }
    enhancedRealFlashMotors(motors);
}

static void psmFlamesGather(ParticleSystemManager* self, float dt)
{
    static bool wasWanted = false;
    if (!enhancedFlamesWanted())
    {
        if (wasWanted) enhancedFlamesClear();
        wasWanted = false;
        return;
    }
    wasWanted = true;
    static std::vector<FlameSum> flames;                // used again: no memory for each frame
    flames.clear();
    for (IParticleSystemInstance* const instance : self->m_instances)
    {
        if (!instance || instance->reserved01() != 0) continue;
        IParticleSystemTemplate* const kind = instance->getTemplate();
        if (!kind) continue;
        const auto known = g_psmFlameKinds.find(kind);
        const FlameTexture* texture;
        if (known != g_psmFlameKinds.end()) texture = known->second;
        else
        {
            // Only fires that go on: explosions and shots have lights of their own (EffectFlashLights.cpp, WeaponLights.cpp).
            texture = (kind->getIsLooping() || !(kind->getEmitTime() > 0.0f)) && enhancedFlameName(kind->getName().c_str()) ? enhancedFlameTexture(static_cast<IParticleSystemTemplateType0*>(kind)->getTextureName().c_str()) : 0;
            g_psmFlameKinds[kind] = texture;
        }
        if (!texture) continue;
        const unsigned int count = psmInstanceA<unsigned int>(instance, 0x28);
        const bool burning = instance->reserved05();
        if (!count && !burning) continue;

        IParticleSystemTemplateType0* const flame = static_cast<IParticleSystemTemplateType0*>(kind);
        FlameSum sum;
        sum.bundle = instance->getEffectController();
        if (!sum.bundle) sum.bundle = instance;
        sum.awake = instance->reserved10();             // false: not seen for 60 frames, then no new pictures come (psmType0Emit)
        if (sum.awake)
        {
            unsigned char** const pictures = psmInstanceA<unsigned char**>(instance, 0x24);
            for (unsigned int i = 0; i < count; ++i)
            {
                unsigned char* const p = pictures[i];
                psmFlameAdd(sum, *texture, flame, psmRawField<Vec3>(p, 0x18), psmRawField<float>(p, 0x24), psmRawField<float>(p, 0x28), psmRawField<float>(p, 0x58),
                            psmRawField<float>(p, 0x0C), psmRawField<float>(p, 0x10), static_cast<int>(psmRawField<unsigned int>(p, 0x54) & 0xFu), 1.0f);
            }
        }
        else if (burning)
        {
            const float life = kind->getTimeToLive() + 0.5f * kind->getRandomTimeToLive(), number = (std::min)(kind->getEmitFrequency() * life, 200.0f);
            const Vec3 base = instance->getPosition();
            for (int i = 0; i < 4; ++i)
            {
                const float t = (static_cast<float>(i) + 0.5f) * 0.25f;
                Vec3 place = base;
                place.y += kind->getEmitSpeed() * life * t * 0.5f;
                psmFlameAdd(sum, *texture, flame, place, t, 0.0f, 1.0f, 1.0f, 0.0f, i, number * 0.25f);
            }
        }
        if (sum.area > 0.0) flames.push_back(sum);
    }
    enhancedFlamesUpdate(flames, self->m_paused ? 0.0f : dt);
}
