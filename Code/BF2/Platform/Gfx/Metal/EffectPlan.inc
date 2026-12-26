// [CHOSEN, not recovered] M13 compiled pass plan (BF2_DX_PASSPLAN=1, off by default). Included inside `class Effect` (Effect.cpp), before apply().
//
// The old pass walk (applyOld -> Runtime::applyPass -> Applier -> applyState/applyShader/applySampler/applyConstants) interprets the pass every time:
// it copies values, converts state words, looks up shaders, parameters and textures by string or map, builds register images and packs them into
// constant buffer bytes. A plan is made once per (technique, pass) from the same data and holds only what a draw needs:
//   - the render, stage and sampler states as (state, word) pairs, the shader pair as device object pointers;
//   - per sampler: the device stage, the texture parameter handle and the sampler state words;
//   - per shader (Direct3D 11/12 facade): the constant buffer image of the static constants and the runs of words that go from parameter storage
//     straight into the constant buffer bytes (the copy plan of the runtime and the layout of packConstantBuffer composed into one list), and the
//     parameters whose newest write decides whether the bytes are current (Runtime::constantsStamp, the same stamp).
// A pass the plan cannot hold (an expression, a selector shader, a shape it does not know) stays on the old path: `unusable`, with the reason logged
// once per technique under BF2_DX_PLANCHECK=1. Nothing is looked up by string, handle map or name while a plan runs, nothing is allocated, no lock is
// taken. Everything is read-only description data except the texture values and parameter words, which are read live.
//
// BF2_DX_PLANCHECK=1 (implies the plan): every apply runs the old walk and the plan with the device setters switched to `capture` (Capture), compares
// the two event lists (state, texture, shader and constant bytes call for call) and logs each difference with effect, technique and pass.
//
// Rules of the D3DX facade kept: an unset texture parameter leaves the stage alone (578086164; but see passWithoutPixelShader), CommitChanges only re-sends constants and
// textures (a pass without expressions has no other dynamic state), the shared parameters come in through pullShared() before the plan runs.

    struct PlanSampler {
        DWORD index = 0;                    // device sampler (257 + slot for the vertex stage)
        bool hasTexture = false;            // the sampler value names a texture state
        bool hasHandle = false;
        bf2fx::Handle texture;              // the texture parameter
        std::vector<std::pair<DWORD, DWORD>> states;   // (D3DSAMP_*, word), without the texture
    };
    struct PlanOp {
        enum Kind : std::uint8_t { Render, Stage, SamplerState, Shader, Sampler, Generic, Dynamic } kind = Render;
        std::uint32_t a = 0, b = 0;         // Render: state; Stage/SamplerState: index, state; Shader: stage; Generic: id, index; Dynamic: id, index (a state with an expression: evaluated every time, as in the old walk)
        DWORD word = 0;
        IUnknown* object = nullptr;         // Shader
        const bf2fx::Value* value = nullptr;   // Generic
        std::uint32_t sampler = 0;          // Sampler: index into PassPlan::samplers
        std::uint32_t dynamic = 0;          // Dynamic: index into PassPlan::dynamics
    };
    // [CHOSEN, not recovered] BF2_DX_DYNSTATE: what a state with an expression reads and what it gave last. Most of them are one parameter, such as `ZFunc = (dwZFunc)`, but Runtime::evaluate
    // looks the parameter up by name and builds a whole Value (type, texts, words) for it, for each such state of a pass and again for each CommitChanges.
    struct PlanDynamic {
        enum Target : std::uint8_t { Other, Render, Stage, SamplerState, Constants } target = Other;
        bool known = false;                 // `inputs` is complete
        bool reference = false;             // the value of the one input as it is
        bool asFloat = false, asColor = false, made = false;
        DWORD state = 0, word = 0;
        std::uint64_t stamp = 0;            // the newest write to an input when `word` / `value` was made
        std::vector<std::uint32_t> inputs;  // parameters
        bf2fx::Value value;                 // Constants
    };
    struct DirectRun { std::uint32_t parameter, source, byteOffset, words, srcType, dstKind; };   // raw copy when srcType and dstKind are both Float, else per word through the same conversion as the register image
    struct PlanShader {
        const bf2fx::Shader* shader = nullptr;
        bool vertex = false;
        bool direct = false;                // constants: bytes straight from parameter storage (Direct3D 11/12 facade)
        std::vector<std::uint32_t> params;  // parameters of the non-sampler bindings: the stamp is the newest write to any of them
        std::vector<std::uint8_t> base;     // constant buffer bytes with the static constants, zero elsewhere
        std::vector<DirectRun> runs;
        std::uint64_t stamp = 0;            // the stamp of the bytes last written
        std::uint64_t seenGeneration = 0;   // the effect generation at which the bytes were last known current: equal again = nothing was written (one compare)
        std::vector<std::uint64_t> paramBits;  // BF2_DX_CHANGELOG: bit p set when parameter p is in `params`
        std::uint64_t checkedClock = 0;        // BF2_DX_CHANGELOG: Runtime::writeClock() when `stamp` was last known current
        std::thread::id thread;             // the thread that wrote the memory above: another thread (a draw-list context) never trusts it, the bytes are repacked
        const void* object = nullptr;       // device shader they were written to
        IUnknown* deviceObject = nullptr;
        std::vector<std::uint32_t> samplers;   // indices into PassPlan::samplers (shader sampler bindings)
    };
    struct PassPlan {
        int state = 0;                      // 0 not made, 1 usable, 2 unusable
        std::vector<PlanOp> ops;
        std::vector<std::uint32_t> commitOps;   // BF2_DX_COMMITOPS: the indices in `ops` that a CommitChanges runs (Dynamic and Sampler); the rest only run in BeginPass
        std::vector<PlanSampler> samplers;
        std::vector<PlanDynamic> dynamics;
        std::vector<PlanShader> shaders;
        std::uint64_t serial = 0;               // BF2_DX_DRAWRUN: names this plan, never used twice
        bool fixedPixel = false;                // the pass sets no pixel shader: a texture parameter without a texture clears its stage (passWithoutPixelShader)
        int runs = 0;                           // BF2_DX_DRAWRUN: 0 not looked at, 1 a draw of this pass can be recorded as a change to the draw before, 2 not
    };
    std::vector<std::vector<PassPlan>>& planStore() {   // [technique][pass] of the instance in use (owner or this context)
        Live& l = live();
        if (!l.plans) l.plans = std::make_shared<std::vector<std::vector<PassPlan>>>();
        if (l.plansStale) {   // BF2_DX_CTXLIVE: other values, and the constant blocks of an earlier recording are gone
            l.plansStale = false;
            for (auto& passes : *static_cast<std::vector<std::vector<PassPlan>>*>(l.plans.get()))
                for (PassPlan& plan : passes) {
                    for (PlanDynamic& d : plan.dynamics) d.made = false;
                    for (PlanShader& ps : plan.shaders) { ps.stamp = ps.seenGeneration = ps.checkedClock = 0; ps.thread = std::thread::id(); ps.object = nullptr; }
                }
        }
        return *static_cast<std::vector<std::vector<PassPlan>>*>(l.plans.get());
    }

    static bool planEnabled() { return passPlanEnabled(); }
    static bool planChecking() { static const bool on = std::getenv("BF2_DX_PLANCHECK") != nullptr; return on; }
    // [TEMP] BF2_DX_DRAWRUNLOG=1 names the passes without a plan too: each of their applies takes the slow walk. RETIRE-WHEN: BF2_DX_DRAWRUN is on by default
    static bool planLogging() { static const bool on = planChecking() || std::getenv("BF2_DX_DRAWRUNLOG") != nullptr; return on; }

    // [CHOSEN, not recovered] The sampler parameter that a pass state names, null when the state is anything else. BF2_DX_PLANSAMPLERREF=0 keeps such passes on the old walk.
    const bf2fx::Value* planNamedSampler(const bf2fx::Value& v) const {
        static const bool off = [] { const char* e = std::getenv("BF2_DX_PLANSAMPLERREF"); return e && e[0] == '0'; }();
        if (off || v.expressionType != 1) return nullptr;
        const auto h = live().runtime.getParameterByName(v.reference);
        if (!h) return nullptr;
        const bf2fx::Value& named = live().runtime.description().parameters[h.parameter].value;
        return named.expression.empty() && named.type.type >= bf2fx::Sampler && named.type.type <= 14 ? &named : nullptr;
    }
    // A sampler value as the plan holds it. False: something dynamic or unknown, the old path keeps the pass.
    bool planSampler(const bf2fx::Value& s, std::uint32_t stage, std::uint32_t slot, PlanSampler& out, std::string& why) {
        auto plain = [](const bf2fx::Value& v) {
            if (!v.expression.empty()) return false;
            for (const auto& st : v.states) if (!st.expression.empty()) return false;
            return true;
        };
        if (!plain(s)) { why = "sampler with an expression"; return false; }
        if (s.type.type < bf2fx::Sampler || s.type.type > 14) { why = "non-sampler reference"; return false; }
        if (const auto h = live().runtime.getParameterByName(s.type.name))
            if (!plain(live().runtime.description().parameters[h.parameter].value)) { why = "sampler parameter with an expression"; return false; }
        out.index = stage == bf2fx::VertexShader ? 257 + slot : slot;
        for (std::size_t i = 0; i < s.stateIds.size(); ++i) {
            const auto id = s.stateIds[i];
            if (id == 4) {
                out.hasTexture = true;
                const auto& v = s.states[i];
                bf2fx::Handle h;
                if (!v.reference.empty()) h = live().runtime.getParameterByName(v.reference);
                else if (!v.words.empty() && v.words[0] < live().runtime.description().objects.size()) h = live().runtime.getParameterByName(live().runtime.description().objects[v.words[0]]);
                if (h) {
                    std::shared_ptr<void> probe;
                    if (!live().runtime.getTexture(h, probe)) { why = "texture reference of wrong type"; return false; }
                    out.hasHandle = true; out.texture = h;
                } else {
                    out.hasHandle = false; out.texture = bf2fx::Handle();
                    if (!v.words.empty() && v.words[0] != 0) { why = "unknown texture object"; return false; }
                }
                continue;
            }
            if (id < 5 || id > 17) { why = "unknown sampler state"; return false; }
            if (s.states[i].words.empty()) { why = "sampler state without data"; return false; }
            out.states.emplace_back(DWORD(id - 4), stateWord(s.states[i], id - 4 == 8));
        }
        return true;
    }

#if defined(BF2_FX_FACADE_D3D11)
    // The constant buffer bytes of a shader as a base image plus runs. False: a shape the plan does not compose (the runtime builds those).
    bool planDirect(const bf2fx::Shader& shader, PlanShader& out, std::string& why) {
        static const bool off = std::getenv("BF2_DX_NOCOPYPLAN") != nullptr || std::getenv("BF2_DX_NODIRECTCONST") != nullptr;
        if (off) { why = "direct constants off"; return false; }
        const auto& cp = live().runtime.planCopy(shader);
        if (!cp.valid) { why = "no copy plan"; return false; }
        if (shader.uniforms.empty()) { why = "asm block (no uniforms)"; return false; }
        std::uint32_t size = 0;
        for (const auto& u : shader.uniforms) size = std::max(size, u.index + u.count);
        size = (size + 15) & ~15u;
        if (!size) { why = "empty constant buffer"; return false; }
        const std::size_t words = cp.image.size();
        std::vector<std::int64_t> wordByte(words, -1);
        std::vector<std::uint32_t> wordKind(words, 0);
        for (const auto& u : shader.uniforms) {
            for (std::uint32_t at = 0; at + 4 <= u.count; at += 4) {
                const std::size_t w = std::size_t(u.constant) * 4 + at / 4;
                if (w >= words) break;
                if (wordByte[w] >= 0) { why = "two uniforms on one register word"; return false; }
                wordByte[w] = std::int64_t(u.index + at);
                wordKind[w] = u.kind;
            }
        }
        std::vector<float> image = cp.image;
        std::vector<std::uint8_t> isStatic(words, 0);
        for (const auto& s : cp.statics) { if (s.first >= words) { why = "static outside the image"; return false; } image[s.first] = s.second; isStatic[s.first] = 1; }
        out.base.assign(size, 0);
        for (std::size_t w = 0; w < words; ++w) {
            if (wordByte[w] < 0) continue;
            std::uint32_t bits;
            if (wordKind[w] == bf2fx::Float) std::memcpy(&bits, &image[w], 4);
            else if (wordKind[w] == bf2fx::Bool) bits = image[w] != 0.0f;
            else bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(image[w]));
            std::memcpy(out.base.data() + wordByte[w], &bits, 4);
        }
        out.runs.clear();
        for (const auto& r : cp.runs) {
            if (r.set != 2) continue;   // integer and bool registers are not in the constant buffer of this facade
            for (std::uint32_t k = 0; k < r.count; ++k) {
                const std::size_t w = std::size_t(r.target) + k;
                if (w >= words) { why = "run outside the image"; return false; }
                if (wordByte[w] < 0 || isStatic[w]) continue;   // not in the buffer, or the static constant wins (statics are applied after the runs)
                if (r.source + k >= live().runtime.parameterWordCount(r.parameter)) { why = "run outside the parameter"; return false; }
                const std::uint32_t byte = std::uint32_t(wordByte[w]);
                if (!out.runs.empty()) {
                    DirectRun& last = out.runs.back();
                    if (last.parameter == r.parameter && last.srcType == r.type && last.dstKind == wordKind[w] && last.source + last.words == r.source + k && last.byteOffset + last.words * 4 == byte) { ++last.words; continue; }
                }
                out.runs.push_back({ r.parameter, r.source + k, byte, 1, r.type, wordKind[w] });
            }
        }
        return true;
    }
#endif

    PlanDynamic planDynamic(std::uint32_t id, const bf2fx::Value& v) const {
        PlanDynamic d;
        if (id < 103) { d.target = PlanDynamic::Render; d.state = kRenderStates[id]; d.asFloat = floatRenderState(d.state); d.asColor = d.state == 34 || d.state == 60; }
        else if (id < 121) { d.target = PlanDynamic::Stage; d.state = kStageStates[id - 103]; d.asFloat = floatStageState(d.state); }
        else if (id >= 165 && id <= 177) { d.target = PlanDynamic::SamplerState; d.state = id - 164; d.asFloat = d.state == 8; }
        else if (id >= 148 && id <= 163) d.target = PlanDynamic::Constants;
        // The inputs as Runtime::evaluate finds them.
        const auto& runtime = live().runtime;
        if (v.expressionType == 1) {
            const auto h = runtime.getParameterByName(v.reference);
            d.known = d.reference = h && runtime.parameterWordCount(h.parameter) != 0;
            if (d.known) d.inputs.push_back(h.parameter);
        } else if (v.expressionType == 0 && !v.program.instructions.empty()) {
            d.known = true;
            for (const auto& b : v.program.bindings) {
                const auto h = runtime.getParameterByName(b.type.name);
                if (h) d.inputs.push_back(h.parameter); else d.known = false;
            }
        }
        return d;
    }

    // Makes the plan of the current technique pass. Returns false (and the reason) when the old path has to keep it.
    bool planBuild(PassPlan& plan, std::string& why) {
        const auto& desc = live().runtime.description();
        const auto& pass = desc.techniques[std::size_t(live().current)].passes[std::size_t(live().active)];
        plan.ops.clear(); plan.commitOps.clear(); plan.samplers.clear(); plan.dynamics.clear(); plan.shaders.clear();
        plan.fixedPixel = passWithoutPixelShader(pass);
        std::vector<const bf2fx::Shader*> order;
        for (const auto& st : pass.states) {
            const bf2fx::Value& v = st.value;
            PlanOp op;
            const bool dynamicValue = !v.expression.empty();
            // `Sampler[1] = (sampler0Clamp);` in a pass with an assembler shader: the value of the named sampler parameter, which nothing writes (its texture is a parameter of its own and is read live).
            const bf2fx::Value* const namedSampler = dynamicValue && st.id == 178 ? planNamedSampler(v) : nullptr;
            if (dynamicValue && !namedSampler && (st.id == 146 || st.id == 147 || st.id == 178)) { why = st.id == 178 ? "sampler state with an expression" : "shader assignment with an expression"; return false; }
            if (st.id == 146 || st.id == 147) {
                const std::uint32_t stage = st.id == 146 ? bf2fx::VertexShader : bf2fx::PixelShader;
                const bf2fx::Shader* shader = nullptr;
                if (v.type.cls == 4 && !v.words.empty()) {
                    bool dynamic = false;
                    shader = live().runtime.planShader(v.words[0], dynamic);
                    if (dynamic) { why = "selector shader"; return false; }
                } else if (v.words.empty() || v.words[0] != 0) { why = "invalid shader assignment"; return false; }
                op.kind = PlanOp::Shader; op.a = stage;
                if (shader) {
                    const auto it = shaders.find(shader->object);
                    if (it == shaders.end() || !it->second) { why = "shader object not created"; return false; }
                    op.object = it->second;
                    PlanShader ps;
                    ps.shader = shader; ps.vertex = shader->stage == bf2fx::VertexShader; ps.deviceObject = it->second;
                    const auto& handles = live().runtime.planHandles(*shader);
                    for (std::size_t bi = 0; bi < shader->bindings.size(); ++bi) {
                        const auto& b = shader->bindings[bi];
                        if (b.set == 3) {
                            if (!handles[bi]) { why = "unknown sampler binding"; return false; }
                            PlanSampler s;
                            if (!planSampler(*live().runtime.planValue(handles[bi]), shader->stage, b.index, s, why)) return false;
                            ps.samplers.push_back(std::uint32_t(plan.samplers.size()));
                            plan.samplers.push_back(std::move(s));
                        } else if (handles[bi]) {
                            if (std::find(ps.params.begin(), ps.params.end(), handles[bi].parameter) == ps.params.end()) ps.params.push_back(handles[bi].parameter);
                        }
                    }
#if defined(BF2_FX_FACADE_D3D11)
                    std::string direct;
                    ps.direct = shader->preshader.instructions.empty() && planDirect(*shader, ps, direct);
                    if (!ps.direct) { ps.base.clear(); ps.runs.clear(); }
#endif
                    plan.shaders.push_back(std::move(ps));
                }
                plan.ops.push_back(op);
                continue;
            }
            if (st.id == 178) {
                PlanSampler s;
                if (!planSampler(namedSampler ? *namedSampler : v, bf2fx::PixelShader, st.index, s, why)) return false;
                op.kind = PlanOp::Sampler; op.sampler = std::uint32_t(plan.samplers.size());
                plan.samplers.push_back(std::move(s));
                plan.ops.push_back(op);
                continue;
            }
            if (dynamicValue) {
                if (!(st.id < 121 || (st.id >= 148 && st.id <= 177))) { why = "state id " + std::to_string(st.id); return false; }
                op.kind = PlanOp::Dynamic; op.a = st.id; op.b = st.index; op.value = &v;
                op.dynamic = std::uint32_t(plan.dynamics.size());
                plan.dynamics.push_back(planDynamic(st.id, v));
                plan.ops.push_back(op);
                continue;
            }
            if (st.id < 103) {
                if (v.words.empty()) { why = "render state without data"; return false; }
                const unsigned s = kRenderStates[st.id];
                op.kind = PlanOp::Render; op.a = s; op.word = stateWord(v, floatRenderState(s), s == 34 || s == 60);
            } else if (st.id < 121) {
                if (v.words.empty()) { why = "stage state without data"; return false; }
                const unsigned s = kStageStates[st.id - 103];
                op.kind = PlanOp::Stage; op.a = st.index; op.b = s; op.word = stateWord(v, floatStageState(s));
            } else if (st.id >= 165 && st.id <= 177) {
                if (v.words.empty()) { why = "sampler state without data"; return false; }
                const unsigned s = st.id - 164;
                op.kind = PlanOp::SamplerState; op.a = st.index; op.b = s; op.word = stateWord(v, s == 8);
            } else if ((st.id >= 148 && st.id <= 164)) {
                op.kind = PlanOp::Generic; op.a = st.id; op.b = st.index; op.value = &v;
            } else { why = "state id " + std::to_string(st.id); return false; }
            plan.ops.push_back(op);
        }
        for (std::size_t i = 0; i < plan.ops.size(); ++i)
            if (plan.ops[i].kind == PlanOp::Dynamic || plan.ops[i].kind == PlanOp::Sampler) plan.commitOps.push_back(std::uint32_t(i));
        return true;
    }

    PassPlan* planFor() {
        if (live().current < 0 || live().active < 0) return nullptr;
        auto& plans = planStore();
        if (plans.empty()) plans.resize(live().runtime.description().techniques.size());
        auto& passes = plans[std::size_t(live().current)];
        if (passes.empty()) passes.resize(live().runtime.description().techniques[std::size_t(live().current)].passes.size());
        PassPlan& plan = passes[std::size_t(live().active)];
        if (plan.state == 0) {
            std::string why;
            plan.state = planBuild(plan, why) ? 1 : 2;
            if (planLogging()) {
                static std::mutex once;             // drawing contexts plan their own copies
                std::lock_guard<std::mutex> guard(once);
                static std::set<std::string> seen;
                static unsigned usable = 0, unusable = 0;
                (plan.state == 1 ? usable : unusable)++;
                const std::string& name = live().runtime.description().techniques[std::size_t(live().current)].name;
                if (plan.state == 2 && seen.insert(name + "/" + why).second)
                    std::fprintf(stderr, "[PLAN] unusable: technique %s pass %d: %s (usable %u, unusable %u so far)\n", name.c_str(), live().active, why.c_str(), usable, unusable);
                else if (plan.state == 1 && ((usable + unusable) % 200) == 0)
                    std::fprintf(stderr, "[PLAN] usable %u, unusable %u\n", usable, unusable);
            }
        }
        return plan.state == 1 ? &plan : nullptr;
    }

#if defined(BF2_FX_FACADE_D3D11)
    // [CHOSEN, not recovered] BF2_DX_DRAWRUN. A pass takes draw runs when a commit of it only copies parameter words into the constant blocks and sets textures: every shader has the direct
    // constant copy, the inputs of every computed state are known (a run may not change them), and no texture stage is written by two samplers with different textures (the last one would win, which a single change does not know).
    static bool planTakesRuns(const PassPlan& plan, const char*& why) {
        why = "no shader";
        if (plan.shaders.empty()) return false;
        why = "a state with an unknown input";
        for (const PlanDynamic& d : plan.dynamics) if (!d.known || d.target == PlanDynamic::Other) return false;   // runParameter answers for the inputs of the others
        bool seen[2] = { false, false };
        why = "constants without a direct copy";
        for (const PlanShader& ps : plan.shaders) {
            const int kind = ps.vertex ? 0 : 1;
            if ((!ps.direct && (!ps.params.empty() || !ps.shader->preshader.instructions.empty())) || seen[kind]) return false;   // a shader without parameters has the same constants in every draw
            seen[kind] = true;
        }
        why = "one stage, two textures";
        for (std::size_t i = 0; i < plan.samplers.size(); ++i)
            for (std::size_t k = i + 1; k < plan.samplers.size(); ++k) {
                const PlanSampler& a = plan.samplers[i];
                const PlanSampler& b = plan.samplers[k];
                if (a.index != b.index || !a.hasTexture || !b.hasTexture) continue;
                if (a.hasHandle != b.hasHandle || a.texture.parameter != b.texture.parameter || a.texture.element != b.texture.element) return false;
            }
        return true;
    }
    bool runLayout(bf2fastparams::RunLayout& out) override {
        if (!planEnabled() || recording || capture || broken || live().current < 0 || live().active < 0) return false;
        if (live().applied != live().generation) return false;   // a value was set after the last commit: the draw before does not have it
        PassPlan* const plan = planFor();
        if (!plan) return false;
        if (!plan->serial) {
            plan->serial = planSerial();
            const char* why = "";
            plan->runs = planTakesRuns(*plan, why) ? 1 : 2;
            if (planLogging() && plan->runs == 2)
                std::fprintf(stderr, "[DRAWRUN] technique %s pass %d takes no runs: %s\n", live().runtime.description().techniques[std::size_t(live().current)].name.c_str(), live().active, why);
        }
        if (plan->runs != 1) return false;
        out.pass = plan->serial;
        out.bytes[0] = out.bytes[1] = 0;
        out.shader[0] = out.shader[1] = nullptr;
        for (const PlanShader& ps : plan->shaders) {
            out.bytes[ps.vertex ? 0 : 1] = static_cast<unsigned>(ps.base.size());
            out.shader[ps.vertex ? 0 : 1] = ps.deviceObject;
        }
        return true;
    }
    // One number for the open pass of this effect, the same in every instance: a plan depends on the description and the device shaders only.
    std::mutex planSerialMutex;
    std::map<std::pair<int, int>, std::uint64_t> planSerials;
    std::uint64_t planSerial() {
        static std::atomic<std::uint64_t> serials{ 0 };
        std::lock_guard<std::mutex> guard(planSerialMutex);
        std::uint64_t& serial = planSerials[std::make_pair(live().current, live().active)];
        if (!serial) serial = serials.fetch_add(1) + 1;
        return serial;
    }
    // The plan of the open pass when `d3dxHandle` is a whole parameter that a draw run may change: it only feeds constants or textures. Null: the normal path.
    PassPlan* planRunParameter(const void* d3dxHandle, const HandleInfo*& i) {
        i = info(reinterpret_cast<D3DXHANDLE>(const_cast<void*>(d3dxHandle)));
        if (!i || i->kind != HandleInfo::Parameter || i->b != UINT32_MAX || i->c != UINT32_MAX || i->d != UINT32_MAX) return nullptr;
        if (pool && std::find(sharedParameters.begin(), sharedParameters.end(), i->a) != sharedParameters.end()) return nullptr;   // a pool value has other readers
        PassPlan* const plan = planFor();
        if (!plan || plan->runs != 1) return nullptr;
        for (const PlanDynamic& d : plan->dynamics)
            if (std::find(d.inputs.begin(), d.inputs.end(), i->a) != d.inputs.end()) return nullptr;   // changes a state, not only constants
        return plan;
    }
    int runWords(const void* d3dxHandle, bool rows, bf2fastparams::RunWord* out, unsigned most) override {
        const HandleInfo* i = nullptr;
        PassPlan* const plan = planRunParameter(d3dxHandle, i);
        if (!plan) return -1;
        std::vector<std::uint16_t> from;
        if (!live().runtime.setterIndices(i->a, rows, from)) return -1;
        unsigned count = 0;
        for (const PlanShader& ps : plan->shaders)
            for (const DirectRun& r : ps.runs) {
                if (r.parameter != i->a) continue;
                if (r.srcType != bf2fx::Float || r.dstKind != bf2fx::Float) return -1;
                for (std::uint32_t k = 0; k < r.words; ++k) {
                    if (r.source + k >= from.size()) return -1;
                    if (from[r.source + k] == 0xFFFF) continue;   // padding of a row: no setter writes it
                    if (count == most) return -1;
                    out[count].from = from[r.source + k];
                    out[count].pixel = ps.vertex ? 0 : 1;
                    out[count].byteOffset = r.byteOffset + k * 4;
                    ++count;
                }
            }
        std::sort(out, out + count, [](const bf2fastparams::RunWord& a, const bf2fastparams::RunWord& b) { return a.pixel != b.pixel ? a.pixel < b.pixel : a.byteOffset < b.byteOffset; });
        return static_cast<int>(count);
    }
    bool runParameter(const void* d3dxHandle, bf2fastparams::RunParameter& out) override {
        out = bf2fastparams::RunParameter();
        const HandleInfo* i = nullptr;
        PassPlan* const plan = planRunParameter(d3dxHandle, i);
        if (!plan) return false;
        const auto& type = live().runtime.description().parameters[i->a].value.type;
        if (textureType(type)) {
            out.texture = true;
            if (type.elements) return false;
            for (const PlanSampler& s : plan->samplers) {
                if (!s.hasTexture || !s.hasHandle || s.texture.parameter != i->a) continue;
                if (s.index >= 16) return false;   // a vertex texture
                bool known = false;
                for (unsigned k = 0; k < out.stages; ++k) known = known || out.stage[k] == s.index;
                if (known) continue;
                if (out.stages == bf2fastparams::RunParameter::kMaxStages) return false;
                out.stage[out.stages++] = s.index;
            }
            return true;
        }
        if (!live().runtime.floatParameterFits(i->a) || !type.columns || type.columns > 4) return false;
        for (const PlanShader& ps : plan->shaders)
            for (const DirectRun& r : ps.runs) {
                if (r.parameter != i->a) continue;
                if (r.srcType != bf2fx::Float || r.dstKind != bf2fx::Float) return false;
                for (std::uint32_t k = 0; k < r.words; ++k) {
                    // A parameter keeps one row of four words per row of the value (Runtime::setFloatsDirect); the value itself is packed.
                    const std::uint32_t word = r.source + k, column = word % 4;
                    if (column >= type.columns) continue;   // padding of the row: no setter writes it
                    const unsigned from = word / 4 * type.columns + column, byte = r.byteOffset + k * 4, pixel = ps.vertex ? 0u : 1u;
                    if (out.places) {
                        bf2fastparams::RunParameter::Place& last = out.place[out.places - 1];
                        if (last.pixel == pixel && last.from + last.floats == from && last.byteOffset + last.floats * 4 == byte) { ++last.floats; continue; }
                    }
                    if (out.places == bf2fastparams::RunParameter::kMaxPlaces) return false;
                    bf2fastparams::RunParameter::Place& p = out.place[out.places++];
                    p.pixel = pixel; p.byteOffset = byte; p.from = from; p.floats = 1;
                }
            }
        return true;
    }
#endif

    void planSamplerRun(const PassPlan& plan, const PlanSampler& p, bool commit) {
        static const bool keepAlways = std::getenv("BF2_DX_OLDNULLTEX") == nullptr;
        const bool keepNull = keepAlways && (commit || !plan.fixedPixel);
        void* tex = nullptr;   // the pointer only: the effect holds the reference for the whole call (no reference-count pair per sampler per draw)
        if (p.hasHandle) live().runtime.getTextureRaw(p.texture, tex);
        if (p.hasTexture && !(keepNull && !tex)) texture(p.index, static_cast<IDirect3DBaseTexture9*>(tex));
        if (!commit) for (const auto& s : p.states) samplerState(p.index, s.first, s.second);
    }

#if defined(BF2_FX_FACADE_D3D11)
    // BF2_DX_FRAMEMEM: a held block that lives in the job arena must still be readable (a shader packed long ago is packed again).
    bool frameBlockUsable(const PlanShader& ps, bool contextSlot) {
        if (contextSlot) return true;
        bf2d9::Device* const fm = bf2d9::frameMemDevice(dev());
        const bf2d9::FrameBlock& b = ps.vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->frameBlock
                                               : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->frameBlock;
        // The draw thread while contexts record has no frame memory to pack into. A block from before is then not a source that lasts: the next frames would find it gone (zeros). Packed again into the vector.
        return fm ? fm->frameBlockFresh(b) : !b.size;
    }
#endif

    void planShaderRun(PlanShader& ps, PassPlan& plan, bool commit) {
        (void)commit;
        bool done = false;
#if defined(BF2_FX_FACADE_D3D11)
        if (ps.direct) {
            std::uint64_t stamp = 0;
            bf2d9::ContextConstants* const slot = bf2d9::contextConstants(bf2d9::shaderKey(ps.deviceObject, ps.vertex));   // Q1: a recording context packs into its own block
            std::vector<std::uint8_t>& bytes = slot ? slot->bytes : (ps.vertex
                ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->constants
                : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->constants);
            bool& held = slot ? slot->held : (ps.vertex
                ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->effectConstants
                : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->effectConstants);
            // [CHOSEN, not recovered] BF2_DX_FRAMEMEM: the block goes into the job arena; the device shader then carries a FrameBlock and the vector is not the source.
            bf2d9::Device* const fm = (slot || ps.base.empty()) ? nullptr : bf2d9::frameMemDevice(dev());
            bf2d9::Device* const cm = (slot && !ps.base.empty()) ? bf2d9::frameMemContext() : nullptr;   // a recording context with an arena of its own: the block goes there, the slot points at it
            bf2d9::FrameBlock& frameBlock = ps.vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->frameBlock
                                                      : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->frameBlock;
            bool upToDate = false;
            if (!forceConstants && ps.thread == std::this_thread::get_id() && ps.object == static_cast<const void*>(ps.deviceObject) && held && (cm ? slot->fsize != 0 : fm ? fm->frameBlockFresh(frameBlock) : (slot ? true : !frameBlock.size))) {
                if (ps.seenGeneration == live().generation) { upToDate = true; ++bf2d9::perfStats().effectPlanFast; }   // no setter ran since: one compare
                else {
                    // [CHOSEN, not recovered] BF2_DX_CHANGELOG=1|2 (off by default; 2 = also runs the stamp walk and logs a disagreement): ask the write log instead of walking every parameter.
                    static const int changeLog = [] { const char* e = std::getenv("BF2_DX_CHANGELOG"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("CHANGELOG"); return v; }();
                    bool logSaysCurrent = false;
                    if (changeLog) {
                        if (ps.paramBits.empty()) {
                            std::uint32_t top = 0;
                            for (const std::uint32_t p : ps.params) top = std::max(top, p);
                            ps.paramBits.assign(std::size_t(top / 64 + 1), 0);
                            for (const std::uint32_t p : ps.params) ps.paramBits[p / 64] |= std::uint64_t(1) << (p % 64);
                        }
                        logSaysCurrent = ps.checkedClock && !live().runtime.changedSince(ps.checkedClock, ps.paramBits);
                    }
                    if (changeLog == 1 && logSaysCurrent) {
                        upToDate = true; ps.seenGeneration = live().generation; ps.checkedClock = live().runtime.writeClock(); ++bf2d9::perfStats().effectPackSkips;
                    } else {
                        stamp = 1;
                        for (const std::uint32_t p : ps.params) stamp = std::max(stamp, live().runtime.parameterVersion(p));
                        if (changeLog == 2 && logSaysCurrent) { static bf2selfcheck::Counter& chk = bf2selfcheck::get("CHANGELOG"); chk.note(ps.stamp != stamp); }
                        if (changeLog == 2 && logSaysCurrent && ps.stamp != stamp)
                            std::fprintf(stderr, "[CHANGELOG check] the write log says shader parameters are unchanged but the stamp walk found a newer write (stamp %llu -> %llu)\n", static_cast<unsigned long long>(ps.stamp), static_cast<unsigned long long>(stamp));
                        if (ps.stamp == stamp) { upToDate = true; ps.seenGeneration = live().generation; ps.checkedClock = live().runtime.writeClock(); ++bf2d9::perfStats().effectPackSkips; }
                    }
                }
            }
            const unsigned long long directStart = bf2d9::perfNow();
            if (!upToDate) {
                if (!stamp) { stamp = 1; for (const std::uint32_t p : ps.params) stamp = std::max(stamp, live().runtime.parameterVersion(p)); }
                std::uint8_t* image;
                if (fm) {
                    image = fm->frameAlloc(static_cast<std::uint32_t>(ps.base.size()), ps.vertex);
                    std::memcpy(image, ps.base.data(), ps.base.size());
                    frameBlock = fm->frameMake(image, static_cast<std::uint32_t>(ps.base.size()));
                } else if (cm) {
                    image = cm->frameAlloc(static_cast<std::uint32_t>(ps.base.size()), ps.vertex);
                    std::memcpy(image, ps.base.data(), ps.base.size());
                    slot->fdata = image; slot->fsize = static_cast<std::uint32_t>(ps.base.size());
                } else {
                    bytes = ps.base;
                    image = bytes.data();
                    if (!slot) frameBlock = bf2d9::FrameBlock();
                    else { slot->fdata = nullptr; slot->fsize = 0; }
                }
                for (const DirectRun& r : ps.runs) {
                    const std::uint32_t* words = live().runtime.parameterWords(r.parameter) + r.source;
                    std::uint8_t* to = image + r.byteOffset;
                    if (r.srcType == bf2fx::Float && r.dstKind == bf2fx::Float) { std::memcpy(to, words, std::size_t(r.words) * 4); continue; }
                    for (std::uint32_t k = 0; k < r.words; ++k) {   // the conversion of the register image and of packConstantBuffer, word for word
                        const float f = float(number(words[k], r.srcType));
                        std::uint32_t bits;
                        if (r.dstKind == bf2fx::Float) std::memcpy(&bits, &f, 4);
                        else if (r.dstKind == bf2fx::Bool) bits = f != 0.0f;
                        else bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(f));
                        std::memcpy(to + k * 4, &bits, 4);
                    }
                }
                held = true;
                if (slot) { slot->stamp = stamp; slot->stampObject = static_cast<const void*>(ps.deviceObject); }
                ps.thread = std::this_thread::get_id(); ps.stamp = stamp; ps.seenGeneration = live().generation; ps.object = static_cast<const void*>(ps.deviceObject);
                ps.checkedClock = live().runtime.writeClock();
                ++bf2d9::perfStats().effectPlanPacks;
                bf2d9::perfStats().effectDirect += bf2d9::perfNow() - directStart;
                ++bf2d9::perfStats().effectDirects;
            }
            if (capture) capture->add(9, ps.shader->object, cm ? Capture::hash(slot->fdata, slot->fsize) : fm ? Capture::hash(frameBlock.data, frameBlock.size) : Capture::hash(bytes.data(), bytes.size()), 0);
            done = true;
        }
#endif
        if (!done) {
#if defined(BF2_FX_FACADE_D3D11)
            // The runtime path for this shader (preshader, an asm block, a shape the direct list does not hold). When no setter ran since the
            // constants were last made and the device shader still holds them, nothing is left to do.
            const bool vertex = ps.vertex;
            const bf2d9::ContextConstants* const heldSlot = bf2d9::contextConstants(bf2d9::shaderKey(ps.deviceObject, ps.vertex));
            const bool held = heldSlot ? heldSlot->held : (vertex ? static_cast<bf2d9::VertexShader*>(static_cast<IDirect3DVertexShader9*>(ps.deviceObject))->effectConstants
                                     : static_cast<bf2d9::PixelShader*>(static_cast<IDirect3DPixelShader9*>(ps.deviceObject))->effectConstants);
            if (!forceConstants && held && frameBlockUsable(ps, heldSlot != nullptr) && ps.thread == std::this_thread::get_id() && ps.object == static_cast<const void*>(ps.deviceObject) && ps.seenGeneration == live().generation) {
                ++bf2d9::perfStats().effectPlanFast;
            } else
#endif
            {
                const std::uint64_t stamp = live().runtime.constantsStamp(*ps.shader);
                if (!constantsCurrent(*ps.shader, stamp)) {
                    static thread_local bf2fx::Registers scratch;
#if defined(BF2_FX_FACADE_D3D11)
                    const unsigned long long mapStart = bf2d9::perfNow();
#endif
                    live().runtime.mapConstantsInto(*ps.shader, scratch);
                    applyConstants(*ps.shader, scratch);
#if defined(BF2_FX_FACADE_D3D11)
                    bf2d9::perfStats().effectMap += bf2d9::perfNow() - mapStart;
                    ++bf2d9::perfStats().effectMaps;
#endif
                }
#if defined(BF2_FX_FACADE_D3D11)
                ps.thread = std::this_thread::get_id(); ps.seenGeneration = live().generation; ps.object = static_cast<const void*>(ps.deviceObject);
#endif
            }
        }
        for (const std::uint32_t i : ps.samplers) planSamplerRun(plan, plan.samplers[i], commit);
    }

    // Runs a plan: the same device calls, in the same order, as the old walk.
    // [CHOSEN, not recovered] BF2_DX_COMMITOPS=1|2 (off by default; 2 = every commit also runs the full op list on a capture and compares the events with the short list). A CommitChanges
    // runs only the Dynamic and Sampler ops, so it walks plan.commitOps (usually 2-6 entries) and not every render/stage/sampler state and shader op of the pass (often 20-40, all skipped).
    // [CHOSEN, not recovered] BF2_DX_DYNSTATE=1|2 (off by default; 2 = also evaluates the old way and compares): a state with an expression is computed only when one of its inputs was written since
    // the last time; the device call is still made on every apply and commit, as before.
    void planDynamicRun(PassPlan& plan, const PlanOp& op) {
#if defined(BF2_FX_FACADE_D3D11)
        static const int mode = [] { const char* e = std::getenv("BF2_DX_DYNSTATE"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("DYNSTATE"); return v; }();
        PlanDynamic& d = plan.dynamics[op.dynamic];
        if (mode && d.known && d.target != PlanDynamic::Other) {
            const auto& runtime = live().runtime;
            std::uint64_t stamp = 0;
            for (const std::uint32_t p : d.inputs) stamp = std::max(stamp, runtime.parameterVersion(p));
            if (!d.made || d.stamp != stamp) {
                if (d.reference && d.target != PlanDynamic::Constants)
                    d.word = stateWord(runtime.description().parameters[d.inputs[0]].value.type, runtime.parameterWords(d.inputs[0]), runtime.parameterWordCount(d.inputs[0]), d.asFloat, d.asColor);
                else {
                    d.value = runtime.evaluate(*op.value);
                    if (d.target != PlanDynamic::Constants) d.word = stateWord(d.value, d.asFloat, d.asColor);
                }
                d.stamp = stamp;
                d.made = true;
                ++bf2d9::perfStats().effectPlanDynamic;
            }
            if (mode == 2) {
                static bf2selfcheck::Counter& chk = bf2selfcheck::get("DYNSTATE");
                const bf2fx::Value computed = runtime.evaluate(*op.value);
                const bool differs = d.target == PlanDynamic::Constants ? computed.words != d.value.words : stateWord(computed, d.asFloat, d.asColor) != d.word;
                chk.note(differs);
                if (differs) { static unsigned shown = 0; if (shown++ < 8) std::fprintf(stderr, "[DYNSTATE check] state id %u[%u]: the kept value differs from a new evaluation\n", op.a, op.b); }
            }
            switch (d.target) {
            case PlanDynamic::Render:       renderState(d.state, d.word); break;
            case PlanDynamic::Stage:        stageState(op.b, d.state, d.word); break;
            case PlanDynamic::SamplerState: samplerState(op.b, d.state, d.word); break;
            default:                        applyState(op.a, op.b, d.value); break;
            }
            return;
        }
        ++bf2d9::perfStats().effectPlanDynamic;
#endif
        const bf2fx::Value computed = live().runtime.evaluate(*op.value);
        applyState(op.a, op.b, computed);
    }
    static int commitOpsMode() { static const int m = [] { const char* e = std::getenv("BF2_DX_COMMITOPS"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("COMMITOPS"); return v; }(); return m; }
    void planRunOp(PassPlan& plan, const PlanOp& op, bool commit) {
        switch (op.kind) {
        case PlanOp::Render:       if (!commit) renderState(op.a, op.word); break;
        case PlanOp::Stage:        if (!commit) stageState(op.a, op.b, op.word); break;
        case PlanOp::SamplerState: if (!commit) samplerState(op.a, op.b, op.word); break;
        case PlanOp::Generic:      if (!commit) applyState(op.a, op.b, *op.value); break;
        case PlanOp::Dynamic:      planDynamicRun(plan, op); break;   // a state with an expression: the old walk evaluates it every time (commit too)
        case PlanOp::Shader:       if (!commit) bindShader(op.a, op.object); break;
        case PlanOp::Sampler:      planSamplerRun(plan, plan.samplers[op.sampler], commit); break;
        }
    }
    void planRun(PassPlan& plan, bool commit) {
        if (!commit) live().fixedPixel = plan.fixedPixel;
        std::size_t shaderIndex = 0;
        if (commit && commitOpsMode()) {
            if (commitOpsMode() == 2) {   // the check: the short list and the full list must make the same device calls
                Capture shortList, fullList;
                capture = &shortList;
                for (const std::uint32_t i : plan.commitOps) planRunOp(plan, plan.ops[i], true);
                capture = &fullList;
                for (const PlanOp& op : plan.ops) planRunOp(plan, op, true);
                capture = nullptr;
                static bf2selfcheck::Counter& chk = bf2selfcheck::get("COMMITOPS");
                chk.note(shortList.events != fullList.events);
            }
            for (const std::uint32_t i : plan.commitOps) planRunOp(plan, plan.ops[i], true);
            for (PlanShader& ps : plan.shaders) planShaderRun(ps, plan, true);
            return;
        }
        for (const PlanOp& op : plan.ops) {
            switch (op.kind) {
            case PlanOp::Render:       if (!commit) renderState(op.a, op.word); break;
            case PlanOp::Stage:        if (!commit) stageState(op.a, op.b, op.word); break;
            case PlanOp::SamplerState: if (!commit) samplerState(op.a, op.b, op.word); break;
            case PlanOp::Generic:      if (!commit) applyState(op.a, op.b, *op.value); break;
            case PlanOp::Dynamic:      planDynamicRun(plan, op); break;   // a state with an expression: the old walk evaluates it every time (commit too)
            case PlanOp::Shader:
                if (!commit) {
                        bindShader(op.a, op.object);
                }
                break;
            case PlanOp::Sampler:      planSamplerRun(plan, plan.samplers[op.sampler], commit); break;
            }
        }
        for (PlanShader& ps : plan.shaders) planShaderRun(ps, plan, commit);
        (void)shaderIndex;
    }

#if defined(BF2_FX_FACADE_D3D11)
    // BF2_DX_PASSREOPEN: the work of a BeginPass of the pass that is already open. At 2 every op the short path leaves out is checked: it must be a set that the
    // engine StateManager would ignore anyway (the device already has the value), and the ops it keeps must be a part of the full list.
    HRESULT reopenPass() {
        pullShared();
        if (passReopenMode() == 2 && planEnabled() && !recording && !broken) {
            if (PassPlan* const plan = planFor()) {
                Capture shortList, fullList;
                capture = &shortList;
                for (const std::uint32_t i : plan->commitOps) planRunOp(*plan, plan->ops[i], true);
                capture = &fullList;
                for (const PlanOp& op : plan->ops) planRunOp(*plan, op, false);
                capture = nullptr;
                std::vector<std::array<std::uint64_t, 4>> left = fullList.events;
                bool different = false;
                for (const auto& e : shortList.events) {
                    auto at = std::find(left.begin(), left.end(), e);
                    if (at == left.end()) different = true; else left.erase(at);
                }
                const bf2d9::StateRedundantProbe probe = bf2d9::stateRedundantProbe();
                void* const manager = static_cast<void*>(mgr());
                for (const auto& e : left) {
                    bool redundant = false;
                    if (probe) {
                        if (e[0] == 1) redundant = probe(manager, 1, unsigned(e[1]), 0, std::uintptr_t(e[2]));
                        else if (e[0] == 3) redundant = probe(manager, 3, unsigned(e[1]), unsigned(e[2]), std::uintptr_t(e[3]));
                        else if (e[0] == 8) redundant = probe(manager, 8, e[1] == bf2fx::VertexShader ? 1u : 0u, 0, std::uintptr_t(e[2]));
                    }
                    if (!redundant) different = true;
                }
                static bf2selfcheck::Counter& chk = bf2selfcheck::get("PASSREOPEN");
                chk.note(different);
            }
        }
        return live().applied == live().generation ? D3D_OK : apply(true);
    }
#endif

    HRESULT planCheck(PassPlan& plan, bool commit) {
        Capture oldWalk, planned;
        forceConstants = true;
        capture = &oldWalk;
        const HRESULT r1 = applyOld(commit);
        capture = &planned;
        planRun(plan, commit);
        capture = nullptr;
        forceConstants = false;
        static unsigned compares = 0, differences = 0;
        ++compares;
        bool same = r1 == D3D_OK && oldWalk.events.size() == planned.events.size();
        std::size_t at = 0;
        if (same) for (; at < oldWalk.events.size(); ++at) if (oldWalk.events[at] != planned.events[at]) { same = false; break; }
        if (!same) {
            ++differences;
            if (differences <= 40) {
                std::fprintf(stderr, "[PLAN] DIFFERENCE %u in technique %s pass %d (%s): old %zu events, plan %zu events, first difference at %zu, old result 0x%08lX\n",
                             differences, live().runtime.description().techniques[std::size_t(live().current)].name.c_str(), live().active, commit ? "commit" : "begin",
                             oldWalk.events.size(), planned.events.size(), at, static_cast<unsigned long>(r1));
                for (std::size_t k = at; k < at + 2; ++k) {
                    if (k < oldWalk.events.size()) std::fprintf(stderr, "    old  [%zu] kind %llu %llu %llu %llu\n", k, (unsigned long long)oldWalk.events[k][0], (unsigned long long)oldWalk.events[k][1], (unsigned long long)oldWalk.events[k][2], (unsigned long long)oldWalk.events[k][3]);
                    if (k < planned.events.size()) std::fprintf(stderr, "    plan [%zu] kind %llu %llu %llu %llu\n", k, (unsigned long long)planned.events[k][0], (unsigned long long)planned.events[k][1], (unsigned long long)planned.events[k][2], (unsigned long long)planned.events[k][3]);
                }
            }
        }
        if (compares % 5000 == 0) std::fprintf(stderr, "[PLAN] %u compares, %u differences\n", compares, differences);
        return r1;
    }

    HRESULT apply(bool commit) {
        if (!planEnabled() || recording || broken || live().current < 0 || live().active < 0) return applyOld(commit);
        ensureShaders();   // a deferred native build must be finished before a plan can name its device shaders
        PassPlan* plan = nullptr;
        try { plan = planFor(); } catch (const bf2fx::Refused&) { return D3DERR_INVALIDCALL; }   // a constant that has no number (a `dword` in a pixel shader)
        if (!plan) {
#if defined(BF2_FX_FACADE_D3D11)
            ++bf2d9::perfStats().effectOldApplies;
#endif
            return applyOld(commit); }
        pullShared();
        if (planChecking()) planCheck(*plan, commit);   // old walk and plan on the capture, nothing reaches the device
        try { planRun(*plan, commit); } catch (const bf2fx::Refused&) { return D3DERR_INVALIDCALL; }   // the old walk answers a refused value the same way
#if defined(BF2_FX_FACADE_D3D11)
        ++bf2d9::perfStats().effectPlanApplies;
#endif
        live().applied = live().generation;
        return D3D_OK;
    }
