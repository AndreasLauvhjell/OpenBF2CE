#!/usr/bin/env python3
"""Derive audited original i386 member blocks from current declaration order.

[CHOSEN, not recovered] analysis policy. These are the shipped SGI STL widths,
not host sizeof values. A mismatch with any documented offset, accessor or total
extent rejects the entire block. An unsupported type never acquires a guessed size.
"""

import re

from constructor_stores import extract


# (first own byte, complete extent, independent accessor anchors).
# Two polymorphic interface bases occupy +0 and +4 in the component templates.
# Fire: C2 08265450; setFireLaunchDelay 08265620; setRoundsPerMinute 082655F0.
# Ammo: C2 082582C0, string +44 ends +48. Target: C2 08278D50, string
# +10/+20/+28, last enum +38. Deviation: C2 0825C8B0. Zoom: C2 0829EC60.
# Derived blocks start after those complete bases (none reuses base tail padding).
SPECS = {
    "FireCompTemplate": (0x8, 0x74, ((0x8265620, "m_fireLaunchDelay", 4),
                                    (0x8265620, "m_fireLaunchDelayTimes30", 4),
                                    (0x82655f0, "m_roundsPerMinute", 4),
                                    (0x82655f0, "m_timePerRound", 4))),
    "AmmoCompTemplate": (0x8, 0x48, ()),
    "ZoomCompTemplate": (0x8, 0x10, ()),
    "DeviationCompTemplate": (0x8, 0x1c, ((0x825c910, "m_fireDevAdd", 4),
                                         (0x825c910, "m_fireDevSub", 4),
                                         (0x825c910, "m_fireDevMax", 4))),
    "TargetCompTemplate": (0x8, 0x3c, ((0x8279ac0, "m_refCount", 4),)),
    "ReplenishingAmmoCompTemplate": (0x48, 0x70, ((0x825c1c0, "m_refCount", 4),
                                               (0x825b790, "m_abilityDrain", 4),
                                               (0x825b790, "m_abilityDrainPerTick", 4),
                                               (0x825b7b0, "m_abilityStrength", 4),
                                               (0x825b7b0, "m_abilityStrengthPerTick", 4))),
    "LPFireCompTemplate": (0x74, 0x80, ((0x82677e0, "m_refCount", 4),
                                      (0x8267040, "m_radioMessageDelay", 4),
                                      (0x8267040, "m_radioMessageDelayTimes30", 4))),
    "MultiFireCompTemplate": (0x74, 0x84, ((0x826b020, "m_refCount", 4),)),
    "DefaultDetonationCompTemplate": (0x8, 0xe4, ((0x8291300, "m_detectionRadius", 4),
                                                (0x828fc40, "m_triggerAngle", 4))),
    "ReplenishDetonationCompTemplate": (0xe4, 0xf0, ((0x8292280, "m_refCount", 4),)),
    # Bundle's 0x17c bytes + EffectProperties' 0x15c bytes (vptr, 42 Vec2s,
    # six flags, alignment). C2 081FBA20 calls both bases at those offsets.
    "EffectBundleTemplate": (0x2d8, 0x340, ((0x81fd910, "m_emitFrequencyScaleFactorLowerBound", 4),)),
    # SimpleObjectTemplate's own last word is +160; these leaves add no interface.
    "SupplyDepotTemplate": (0x164, 0x218, ((0x81bbc70, "m_healRate", 4),
                                         (0x81bbc70, "m_inverseHealRate", 4),
                                         (0x81bbc70, "m_initialHealth", 4),
                                         (0x81bbc70, "m_maxHealth", 4),
                                         (0x81bbc70, "m_healthRegeneration", 4))),
    "GrapplingHookRopeTemplate": (0x164, 0x1d4, ((0x8181db0, "m_refCount2", 4),
                                              (0x817d680, "m_seatAnimationSystem", 4))),
    # SimpleObject leaves: the macro-defined refcount is the first own word.
    # The named getters independently load that word, after the complete base.
    "DestroyableWindowTemplate": (0x164, 0x170, ((0x81753a0, "m_refCount", 4),)),
    "EnvMapTemplate": (0x164, 0x16c, ((0x8202830, "m_refCount", 4),)),
    "HookLinkTemplate": (0x164, 0x168, ((0x81a5e20, "m_refCount", 4),)),
    "LadderTemplate": (0x164, 0x16c, ((0x818cd80, "m_refCount", 4),)),
    "RopeLinkTemplate": (0x164, 0x168, ((0x81a59e0, "m_refCount", 4),)),
    "ZiplineRopeTemplate": (0x164, 0x170, ((0x81d6160, "m_refCount", 4),)),
    "ZiplineTemplate": (0x164, 0x18c, ((0x81d66d0, "m_refCount", 4),)),
    "DestroyableWindowsBundleTemplate": (0x17c, 0x1c0, ((0x81767c0, "m_refCount", 4),)),
    "TriggerableTargetTemplate": (0x17c, 0x1a8, ((0x81c9830, "m_refCount", 4),)),
    "TriggerableTemplate": (0x17c, 0x1a0, ((0x81c9580, "m_refCount", 4),
                                        (0x81c6050, "m_float190", 4))),
    "LadderContainerTemplate": (0x308, 0x30c, ((0x818d190, "m_refCount", 4),)),
    "ZiplineContainerTemplate": (0x308, 0x30c, ((0x81d6df0, "m_refCount", 4),)),
    "GrapplingHookRopeContainerTemplate": (0x308, 0x310, ((0x8182140, "m_refCount", 4),)),
    "VehicleHudCompTemplate": (8, 0xb0, ((0x822cf90, "m_refCount", 4),
                                        (0x822d0e0, "m_vehicleHudInfo.guiIndex", 4),
                                        (0x822d320, "m_vehicleHudInfo.showInfo", 1))),
    # C1 0822CEF0 constructs the record's strings/vector/Vec2. The accessors
    # receive the enclosing component template; its record begins at +18.
    "VehicleHudInfo": (0, 0x50, ((0x822d0e0, "guiIndex", 4, 0x18),
                                 (0x822d320, "showInfo", 1, 0x18))),
    # C1 08227410 / 08230740 construct fourteen / ten SGI strings. The
    # containing template's script writer independently reads the Help groups
    # and first weapon icon; the icon constructor also stores the final word.
    "HelpHudInfo": (0, 0x38, ((0x8226b10, "closeToHelpStringKeyNeutral", 4, 0x10),
                              (0x8226b10, "closeToHelpSoundKeyEnemy", 4, 0x10))),
    "WeaponHudIcons": (0, 0x28, ((0x822f8f0, "weaponIcon", 4, 0x60),
                                 (0x8230740, "ammoIcon", 4))),
    # C2 0838FB50 stores a borrowed vertex-vector reference at +0 and the
    # two owned vectors at +0c/+18. Getters independently access +8 and +68.
    "BspBuilder": (0, 0x6c, ((0x8390cb0, "m_root", 4),
                              (0x8390ce0, "m_numFaceReferences", 4))),
    "WeaponHudCompTemplate": (8, 0x88, ((0x8230800, "m_refCount", 4),
                                       (0x8230990, "m_hudInfo.guiIndex", 4),
                                       (0x8231020, "m_hudInfo.showInfo", 1))),
    "WarningHudCompTemplate": (8, 0x2c, ((0x822e300, "m_refCount", 4),
                                        (0x822e450, "m_hudInfo.warningType", 4))),
    "HelpHudCompTemplate": (8, 0x5c, ((0x8227500, "m_refCount", 4),
                                     (0x8227a10, "m_closeToDistance", 4))),
    # These first bytes reuse documented base tail padding on the Itanium ABI.
    "EmitterTemplate": (0x161, 0x484, ((0x82011b0, "m_startProbability", 4),)),
    "KitPartTemplate": (0x17a, 0x194, ((0x8188400, "m_boneNameIndex", 2),
                                      (0x8188430, "m_copyLinksCount", 4))),
    "KitTemplate": (0x198, 0x1f0, ((0x8186080, "m_unlockItems", 4),)),
    "GenericProjectileTemplate": (0x180, 0x224, ((0x8287e70, "m_tracerInterval", 4),
                                               (0x8287d70, "m_damageMandownSoldiers", 1))),
    "DecalTemplate": (0x30, 0x38, ((0x81f8f20, "m_refCount", 4),)),
    # SimpleObjectTemplate 0x164 + EffectProperties 0x15c, then this member block.
    "AirDraftEffectBundleTemplate": (0x2c0, 0x2d4, ()),
    "ParticleTemplate": (0x34, 0x7f0, ((0x820c880, "m_refCount", 4),
                                      (0x820c2d0, "m_collisionEffectTemplate", 4))),
    "AbilityGLCompTemplate": (8, 0x20, ((0x82173b0, "m_info.hasAmmoAbility", 1),
                                       (0x82173d0, "m_info.radarRadius", 4))),
    "AreaObjectTemplate": (0x17c, 0x1c8, ((0x816b4a0, "m_triggerRadius", 4),)),
    "EntryPointTemplate": (0x164, 0x168, ()),
    "GroundEffectBundleTemplate": (0x164, 0x168, ()),
    # C2 0833EE20 leaves +80 untouched before the registry at +84. The index
    # accessor independently reads the array at +90, agreeing with C2 0833F185.
    "RagDollTemplate": (0, 0x290, ((0x83409d0, "m_particleIndexes", 4),)),
    # reload writes the otherwise untouched +138 tick, not FireComp's tick.
    "ThrownFireComp": (0x128, 0x18c, ((0x826f3c0, "m_reloadStartedAtTick", 4),
                                      (0x826f3c0, "m_reloading", 1))),
    # C2 081B84B0: BundleTemplate + the ISoldierTemplate secondary vptr,
    # followed by this complete member block. The string at +204 is not padding.
    "SoldierTemplate": (0x180, 0x280, ((0x81b9110, "m_ridingWithOffset", 4),)),
    # C2 081DE0C0 constructs RotationalBundleTemplate before the +214 block.
    # makeScript 081DE53D keeps this in ESI; 081DE9EA/081DEA52 load worldFOV.
    "CameraTemplate": (0x214, 0x328, ((0x81de520, "m_worldFOV", 4),)),
    "OverheadCamera": (0x140, 0x210, ((0x81e9630, "m_isActive", 1),
                                      (0x81e96b0, "m_cameraId", 4))),
    # C2 08262B90: the two matrices end at +110; getFireState loads +124.
    "FireComp": (0x14, 0x128, ((0x8262740, "m_fireAtTick", 4),
                               (0x82627e0, "m_fireState", 4))),
    # C2 081C4C80: the two skipped words lie between +14c and the +158 vector.
    "Triggerable": (0x140, 0x170, ((0x81c9480, "m_refCount", 4),)),
    # C2 081C6500, factory 081C9980 allocates 0x1e8; deactivate independently
    # reads reverse and decrements the cycle count before switching direction.
    "TriggerableTarget": (0x140, 0x1e8, ((0x81c7ce0, "m_reverse", 4),
                                        (0x81c7ce0, "m_cyclesRemaining", 4))),
    # C2 081F9000 stores the block after the two secondary interfaces.
    # The emitter counter and TTL override have independent accessors.
    "EffectBundle": (0x144, 0x190, ((0x81f9d40, "m_numEmittersPlaying", 4),
                                   (0x81fd610, "m_overrideTimeToLive", 1))),
    # C2 081F39F0 / 08215060 construct the map after SimpleObject's +138
    # extent. Material comparisons independently anchor the live member block.
    "AirDraftEffectBundle": (0x138, 0x1b8, ((0x81f4bb0, "m_material", 4),)),
    "WheelEffectBundle": (0x138, 0x1a8, ((0x8215c00, "m_material", 4),)),
    # C2 081B9230: five twelve-byte vectors, health, three flags and timer.
    "SupplyDepot": (0x138, 0x18c, ((0x81baa60, "m_depotTemplate", 4),
                                  (0x81ba670, "m_lastUpdate", 4))),
    # C2 0816C3B0 has one vptr, list sentinel and WeakPtr control pointer.
    "ArtilleryHandler": (4, 0x30, ((0x816dc00, "m_fireAtTick", 4),
                                   (0x816dc00, "m_fireDelayTicks", 4))),
    # C2 08325C90 / 08328680 and C1 08325CC0 / 08328810: one vptr,
    # four payload words / refcount, Vec3, sector and SGI vector. Independent
    # getters bound both blocks; the MSVC vector's extra word is not used here.
    "PortalEvent": (4, 0x14, ((0x8325d30, "m_type", 4),
                               (0x8325d60, "m_portalId", 4))),
    "PortalPassing": (4, 0x24, ((0x8328ca0, "m_refCount", 4),
                                 (0x8328b10, "m_sector", 4))),
}

# These blocks are attested only for the exact world-scope class, not a nested
# or unrelated declaration with the same final component of its name.
EXACT_WORLD_SPECS = {"HelpHudInfo", "WeaponHudIcons", "AirDraftEffectBundle",
                     "WheelEffectBundle", "SupplyDepot", "ArtilleryHandler",
                     "PortalEvent", "PortalPassing"}

# Compact native cullers have no declaration-order layout. Validate every mapped
# comment against an exact original access: (body, instruction, offset, width).
# A None width denotes a receiver call and includes its required direct target.
# Aggregate anchors identify the first byte only; they prove no interior bounds.
COMMENT_ANCHORS = {
    "dice::hfe::world::QuadTreeCuller": {
        "m_refCount": (0x831d0e0, 0x831d0fa, 4, 4),
        "m_numberOfObjects": (0x831d0e0, 0x831d101, 8, 4),
        "m_insertingObject": (0x831db60, 0x831db93, 0x14, 4),
        "m_queryOrigin": (0x831e0c0, 0x831e0ff, 0x18, 4),
        "m_queryRadius": (0x831e0c0, 0x831e102, 0x1c, 4),
        "m_queryOut": (0x831e6c0, 0x831e712, 0x20, 4),
        "m_queryPredicator": (0x831e6c0, 0x831e70f, 0x28, 4),
        "m_queryGeneration": (0x831d0e0, 0x831d1ad, 0xd4, 4),
        "m_root": (0x831e6c0, 0x831e6d5, 0xd0, 4),
        "m_queryAllVisible": (0x831e6c0, 0x831e71b, 0x24, 4),
        "m_queryFrustum": (0x831e6c0, 0x831e718, 0x2c, 4),
        "m_queryPlanes": (0x831e6c0, 0x831e73a, 0x30, None, 0x831ce50),
        "m_queryPlaneCount": (0x831e6c0, 0x831e73f, 0x90, 4),
        "m_directionNormalized": (0x831d0e0, 0x831d165, 0xac, 4),
        "m_horizontalHalfLength": (0x831ecf0, 0x831ee4f, 0xc8, 4),
        "m_directionOut": (0x831ecf0, 0x831ed1f, 0xcc, 4),
    },
    "dice::hfe::world::BinTreeCuller": {
        "m_refCount": (0x8304610, 0x830462d, 4, 4),
        "m_root": (0x8304610, 0x8304634, 8, 4),
        "m_locked": (0x8304610, 0x8304683, 0xa44, 1),
        "m_queryOut": (0x8305470, 0x83054ec, 0x238, 4),
        "m_queryPredicator": (0x8304610, 0x830463b, 0xc, 4),
        "m_queryRadius": (0x8305470, 0x83054e6, 0x4c, 4),
        "m_queryFrustum": (0x8304610, 0x830467e, 0x50, None, 0x82b1b40),
        "m_queryAllVisible": (0x8305470, 0x83054f5, 0x23c, 4),
        "m_direction": (0x8304610, 0x8304663, 0x34, 4),
        "m_directionOverLengthSquared": (0x8304610, 0x830466f, 0x40, 4),
        "m_directionOut": (0x8305b30, 0x8305b56, 0x240, 4),
        "m_traversalChild": (0x83058d0, 0x8305a88, 0x240, 4),
        "m_traversalNode": (0x8304d90, 0x8304dae, 0x644, 4),
    },
}

# Validate the complete input tail independently of the earlier native-STL fields.
# C2 081962E0, getIsDucking 08181210, setGiveUnmannedInput 08181280.
BLOCKS = {
    "PlayerControlObject": ("m_isDucking", "_pad3BB", 0x290, 0x3bc,
                            ((0x8181210, "m_isDucking", 1),
                             (0x8181280, "m_giveUnmannedInput", 1))),
    # C2 081DA673..081DA6FD; D1 owns the vector beginning at +2dc.
    "Camera": ("_words2B4", "m_updateCameraRecoil", 0x2b4, 0x2f8,
               ((0x81dfc00, "_vector2DC", 4),
                (0x81dc1d0, "m_updateCameraRecoil", 1))),
}

# Member records use only scalar fields, SGI strings/vectors and Vec2. Their
# derived order is checked again at containing-class accessor offsets above.
RECORDS = {"VehicleHudInfo": 0x50, "VehicleHudIcons": 0x48,
           "WeaponHudInfo": 0x48, "WeaponHudIcons": 0x28,
           "WarningHudInfo": 0xc, "HelpHudInfo": 0x38, "AbilityGLInfo": 8}

SCALARS = {"bool": (1, 1), "char": (1, 1), "unsigned char": (1, 1),
           "short": (2, 2), "unsigned short": (2, 2), "int": (4, 4),
           "unsigned int": (4, 4), "float": (4, 4), "double": (8, 4),
           "Vec2": (8, 4), "Vec3": (12, 4), "Vec4": (16, 4), "Mat4": (64, 4),
           # Plane3 is a Vec3 and float. Frustum is pointer-free: its last word
           # is +0x1E4 (C1 082B1B40), and BinTreeCuller places it at +50 before
           # the +238 output pointer. These are original widths, not sizeof.
           "Plane3": (16, 4), "Frustum": (0x1e8, 4),
           "RandomDistribution": (20, 4), "Random": (4, 4),
           "OverTimeDistribution": (0x1ac, 4), "std::string": (4, 4),
           "std::intptr_t": (4, 4), "std::uintptr_t": (4, 4),
           "std::uint8_t": (1, 1), "LocalBoundingBox": (0x3c, 4),
           "long long": (8, 4), "unsigned long long": (8, 4), "signed long long": (8, 4),
           "io::PlayerInput": (0x114, 4),
           # This source owner wraps the original AirDraft sound-node pointer
           # (ELF +1ac, PE +1c4); no other unique_ptr/deleter layout is inferred.
           "std::unique_ptr<ObjectSoundNodeFixed>": (4, 4),
           "FireRate": (4, 4), "FireState": (4, 4),
           # PortalEvent C2 08325C90 copies a four-byte argument to +4;
           # getType 08325D30 returns the same four-byte value.
           "PortalEventType": (4, 4),
           "io::PlayerInputMap": (4, 4), "TargetSystem": (4, 4), "ReplenishingType": (4, 4)}
SCALARS.update({name: (size, 4) for name, size in RECORDS.items()})

# Own bodies and their callees were read in full. Fire's only setter writes
# +38/+3c (082655F0); Supply's only call constructs its base; ReplenishingAmmo's
# base ends at +48. GrapplingHookRope's base and updateFlags do not reach +1d0.
# These entries assert absence of initialization, never a numeric default.
UNTOUCHED = {
    "FireCompTemplate": (0x8265450, {"m_unknown24", "m_unknown28"}, {"setRoundsPerMinute"}),
    "ReplenishingAmmoCompTemplate": (0x825b5a0, {"m_abilityDrainPerTick"}, set()),
    "SupplyDepotTemplate": (0x81bb520, {"m_maxHealth"}, set()),
    "GrapplingHookRopeTemplate": (0x817cbc0, {"m_awakeTime"}, {"updateFlags"}),
    # The base ends at +128; the matrix fill covers +140..+17f only.
    "ThrownFireComp": (0x826ee80, {"m_reloadStartedAtTick"}, set()),
    # C2 082A2A30 / C1 082A2B30: RotationalBundle ends at +1b0;
    # own stores skip +1f4 and updateFlags(0, 0x800) only clears the tick flag.
    # BF2.exe 0067F270 / dedicated PE 00629480 skip the corresponding +20c.
    "EngineBase": (0x82a2a30, {"m_float1F4"}, {"updateFlags"}),
    "PlayerControlObject": (0x81962e0, {"_dword210"}, set()),
    "Camera": (0x81da3f0, {"_word2F0"}, set()),
    "OverheadCamera": (0x81e7ce0, {"m_unaccessed160"}, set()),
    "TurnableRemoteControlledObject": (0x81cad70, {"m_projectionAxis", "m_rotationAxis", "m_fixedAxis"}, set()),
    "ArmorGLComp": (0x8217470, {"m_dword22C", "m_dword230", "m_byte25C", "m_lastHitTimeout"}, set()),
    "FireComp": (0x8262b90, {"m_cachedMagazineCount"}, set()),
    # C2 0816E5E0 / C1 0816E6F0 skip +16c; Bundle ends at +13c and
    # updateFlags touches only the Object flag word. Windows +184 is also
    # untouched (client 5EAA10, dedicated 58BD90).
    "ControlPoint": (0x816e5e0, {"m_capturingState"}, {"updateFlags"}),
    # Bundle ends at +17c; the vector ends at +188 and the box starts at +18c.
    # C2/C1 0816B200/0816B2B0, client 5FFC50, dedicated 59C170 skip the radius.
    "AreaObjectTemplate": (0x816b200, {"m_triggerRadius"}, set()),
}


def representation(typ, array=""):
    typ = re.sub(r"\s+", " ", typ.strip())
    if typ.endswith(("*", "&")):
        result = (4, 4)
    elif typ in SCALARS:
        result = SCALARS[typ]
    elif typ.startswith("Math::") and typ[6:] in SCALARS:
        result = SCALARS[typ[6:]]
    elif typ.startswith("std::vector<"):
        result = (20 if re.fullmatch(r"std::vector<\s*bool\s*>", typ) else 12, 4)
    elif typ.startswith("std::list<"):
        result = (4, 4)
    elif typ.startswith("WeakPtr<"):
        result = (4, 4)  # one original control-block pointer
    elif typ.startswith(("std::map<", "std::set<")):
        # ArmorGLComp C2 0821DAF0 stores the node pointer/count at +10/+14;
        # its next tree begins at +1c. RagDollTemplate's tree at +84 has the
        # same twelve-byte extent, ending at the index array at +90.
        result = (12, 4)
    else:
        return None
    if array:
        dimensions = re.findall(r"\[\s*(0x[0-9a-fA-F]+|[0-9]+)\s*\]", array)
        if not dimensions or "".join("[" + d + "]" for d in dimensions) != re.sub(r"\s", "", array):
            return None
        size, align = result
        for d in dimensions:
            size *= int(d, 0)
        result = (size, align)
    return result


def flatten(fields, records):
    result = []
    for field in fields:
        children = records.get(field["type"])
        if not children or field["array"]:
            result.append(field)
            continue
        for child in children:
            result.append(dict(child, name=field["name"] + "." + child["name"],
                               offset=field["offset"] + child["offset"], layout=field["layout"]))
    return result


def derive(fields, start, extent, anchors=(), image=None, records=None):
    """Return derived fields only when every independent constraint agrees."""
    cursor, result = start, []
    for index, field in enumerate(fields):
        if field.get("bit_width") and (field["type"] != "unsigned char" or field["bit_width"] > 8
                                      or (index and fields[index - 1].get("bit_width"))):
            return None, "unsupported packed bit-field layout"
        sa = representation(field["type"], field["array"])
        if sa is None:
            return None, "unsupported original type: " + field["type"]
        size, align = sa
        cursor = (cursor + align - 1) // align * align
        if field["offset"] is not None and field["offset"] != cursor:
            return None, "%s: declaration order +0x%x disagrees with documented +0x%x" % (field["name"], cursor, field["offset"])
        result.append(dict(field, offset=cursor, layout="declaration order; original i386 widths; checked offsets/accessors"))
        cursor += size
    if (cursor + 3) // 4 * 4 != extent:
        return None, "declaration extent +0x%x disagrees with original +0x%x" % ((cursor + 3) // 4 * 4, extent)
    result = flatten(result, records or {})
    by_name = {f["name"]: f for f in result}
    for anchor in anchors:
        address, name, width = anchor[:3]
        receiver_offset = anchor[3] if len(anchor) == 4 else 0
        field = by_name.get(name)
        if field is None or image is None:
            return None, "missing accessor validation: " + name
        accesses = extract(image.instructions(address), image, include_reads=True)
        if not any(e["kind"] in ("load", "store") and e.get("offset") == field["offset"] + receiver_offset
                   and e.get("width") == width and (not e.get("indexed") or field["array"])
                   for e in accesses):
            return None, "accessor 0x%x disagrees with derived %s +0x%x" % (address, name, field["offset"])
    return result, "validated declaration order and original i386 extent" + ("; ELF accessors " + ";".join("0x%x" % a for a in sorted({anchor[0] for anchor in anchors})) if anchors else "")


def augment(members, image):
    result, reports = dict(members), {}
    records = {}
    for cls, fields in members.items():
        short = cls.rsplit("::", 1)[-1]
        if short in RECORDS and cls == "dice::hfe::world::" + short:
            derived, _ = derive(fields, 0, RECORDS[short])
            if derived is not None:
                records[short] = derived
    for cls, fields in members.items():
        short = cls.rsplit("::", 1)[-1]
        if short not in SPECS or (not cls.startswith("dice::hfe::world::") and cls != "dice::anim::RagDollTemplate"):
            continue
        if short in EXACT_WORLD_SPECS and cls != "dice::hfe::world::" + short:
            continue
        if any(f["type"] in RECORDS and f["type"] not in records for f in fields):
            reports[cls] = "nested record layout not established"
            continue
        derived, reason = derive(fields, *SPECS[short], image=image, records=records)
        reports[cls] = reason
        if derived is not None:
            result[cls] = derived
        elif "disagrees" in reason:
            result[cls] = [dict(f, offset=None) for f in fields]
    for cls, fields in members.items():
        short = cls.rsplit("::", 1)[-1]
        if short not in BLOCKS or cls != "dice::hfe::world::" + short:
            continue
        first, last, start, extent, anchors = BLOCKS[short]
        names = [f["name"] for f in fields]
        if first not in names or last not in names:
            reports[cls] = "named member block not established"
            continue
        begin, end = names.index(first), names.index(last) + 1
        derived, reason = derive(fields[begin:end], start, extent, anchors, image)
        reports[cls] = reason
        if derived is not None:
            result[cls] = fields[:begin] + derived + fields[end:]
        elif "disagrees" in reason:
            result[cls] = fields[:begin] + [dict(f, offset=None) for f in fields[begin:end]] + fields[end:]
    for cls, anchors in COMMENT_ANCHORS.items():
        if cls not in members:
            continue
        events, rejected, checked = {}, [], []
        for field in members[cls]:
            if field["offset"] is None:
                checked.append(field)
                continue
            anchor = anchors.get(field["name"])
            valid = False
            if anchor is not None:
                body, address, offset, width = anchor[:4]
                if body not in events:
                    events[body] = extract(image.instructions(body), image, include_reads=True)
                valid = field["offset"] == offset and any(
                    e["address"] == address and e.get("offset") == offset and
                    ((width is None and e["kind"] == "call" and e.get("target") == anchor[4]) or
                     (width is not None and e["kind"] in ("load", "store") and
                      e.get("width") == width and (not e.get("indexed") or field["array"])))
                    for e in events[body])
            checked.append(field if valid else dict(field, offset=None))
            if not valid:
                rejected.append(field["name"])
        result[cls] = checked
        reports[cls] = ("comment offset disagrees with original instruction: " + ", ".join(rejected)
                        if rejected else "validated comment offsets against exact ELF instructions")
    return result, reports
