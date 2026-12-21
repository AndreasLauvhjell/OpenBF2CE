# Real-life fire rates of the vanilla weapons (reference table)

> **This file is a reference table ADDED by the realistic-fire-rates branch. The game does not load it.** The branch ships no
> weapon data. To use a value, put it in the weapon's own `.tweak` file (see [the tutorial](../realistic-fire-rates-tutorial.md))
> in your mod's weapons archive.

The figures are cyclic rates (full auto) taken from public summaries; the pages were not opened one by one. "Vanilla" is the
value in the 1.50 files. "Realistic" is the value nearest the common real figure that is also even per tick (see Method).
"Recommended" is the same, except that a damage-per-second increase above 25 % is replaced by a lower even value.
`[INFERRED]` marks an assumed model or variant. Ticks per shot are given at 120 Hz (1800 ticks per minute is the retail 30 Hz).

## Method

1. Real figures are cyclic rates (full-auto). They come from web search summaries of the cited pages; the pages were
   not opened one by one. "Common" is the figure most sources repeat. Where sources give only a range, it is a middle
   value chosen here. `[INFERRED]` marks an assumed model or variant.
2. An rpm is "even" when `7200 / rpm` (ticks per shot at 120 Hz) is whole or within 3 % of a whole tick. Even values
   at both 120 and 240 Hz between 300 and 1200: 300, 360, 400, 423, 450, 480, 514, 553, 600, 654, 720, 800, 900,
   1028, 1200. The values 423, 514, 553, 654 and 1028 are the rounded-down `7200 / n`: the first interval is the
   normal one and a longer interval appears about once per 70-500 shots. A late refire (see "Open points") costs them
   less than 0.2 % of average rate. At 240 Hz, 423 and 553 have a longer interval for 4 % of shots.
3. "Realistic" is the even value nearest the common figure.
4. "Recommended" is the same, except that a damage-per-second increase above 25 % is replaced by a lower even value.
5. Damage per second and recoil/spread per second change by the same percentage as rpm, because damage and recoil
   per shot are unchanged.

## Automatic and burst weapons

| Object | Real model | Vanilla | Real min | Real common | Real max | Sources | Realistic | Recommended | DPS change | Comment |
|---|---|---|---|---|---|---|---|---|---|---|
| `usrif_m16a2` | M16A2 | 900 | 700 | 800 | 900 | [1] [2] | 800 | **800** | -11 % | Burst/semi in game; rpm sets the burst speed. |
| `usrif_m203` | M16A2 + M203 (rifle part) | 900 | 700 | 800 | 900 | [1] [2] | 800 | **800** | -11 % | Keep equal to usrif_m16a2. |
| `usrif_m4` | M4 / M4A1 [INFERRED: auto fire in game] | 600 | 700 | 800 | 970 | [3] [4] | 800 | **720** | +20 % | 800 is +33 %. 720 stays inside the real range. |
| `rurif_ak47` | AKM [INFERRED] | 600 | 600 | 600 | 600 | [5] [6] | 600 | **600** | 0 |  |
| `rurif_gp25` | AKM + GP-25 (rifle part) | 600 | 600 | 600 | 600 | [5] | 600 | **600** | 0 |  |
| `rurif_ak101` | AK-101 | 600 | 600 | 600 | 600 | [7] | 600 | **600** | 0 |  |
| `rurif_gp30` | AK-101 + GP-30 (rifle part) | 600 | 600 | 600 | 600 | [7] | 600 | **600** | 0 |  |
| `rurrif_ak74u` | AKS-74U | 600 | 650 | 700 | 735 | [8] [9] | 720 | **720** | +20 % |  |
| `chrif_type95` | QBZ-95 | 600 | 650 | 650 | 650 | [10] | 654 | **654** | +9 % | The QBZ-95B carbine is faster (about 800); the game model is the rifle. |
| `chrif_type85` | Type 85 SMG | 900 | 650 | 780 | 800 | [11] [12] | 800 | **800** | -11 % | Sources disagree on the lower figure. |
| `chlmg_type95` | QBB-95 | 900 | 600 | 650 | 650 | [13] [10] | 654 | **654** | -27 % | Large nerf. Veto candidate. |
| `chlmg_type95_stationary` | QBB-95 (deployed) | 900 | 600 | 650 | 650 | [13] | 654 | **654** | -27 % | Keep equal to chlmg_type95. |
| `eurif_famas` | FAMAS F1 [INFERRED] | 900 | 900 | 950 | 1000 | [14] | 900 | **900** | 0 | G2 would be 1000-1100. |
| `eurif_fnp90` | FN P90 | 900 | 850 | 900 | 1100 | [15] | 900 | **900** | 0 |  |
| `eurif_hk21` | HK21 / HK21E [INFERRED] | 600 | 800 | 800 | 900 | [16] [17] | 800 | **720** | +20 % | 800 is +33 %. 720 is below the HK21E figure. |
| `eurif_hk53a3` | HK53A3 | 600 | 700 | 700 | 750 | [18] | 720 | **720** | +20 % | No A3-only figure found. |
| `gbrif_sa80a2_l85` | L85A2 | 600 | 610 | 700 | 775 | [19] [20] | 720 | **720** | +20 % | Official range 610-775; 700 is a middle value. 654 is the milder choice. |
| `usrif_sa80` | L85A1 (medic unlock) [INFERRED] | 600 | 610 | 700 | 775 | [19] | 720 | **720** | +20 % | Figures are for the A2. |
| `sasrif_fn2000` | FN F2000 | 600 | 850 | 850 | 850 | [21] | 800 | **720** | +20 % | 800 is +33 %. 720 is below the real figure. |
| `sasrif_g36e` | G36E | 900 | 750 | 750 | 750 | [22] | 720 | **720** | -20 % | Nerf from 900. Burst/semi in game. |
| `usrif_g36c` | G36C | 600 | 750 | 750 | 750 | [22] | 720 | **720** | +20 % |  |
| `sasrif_g36k` | G36K (Special Forces) | 600 | 750 | 750 | 750 | [22] | 720 | **720** | +20 % | xpack file; not in the test files. |
| `sasrif_mg36` | MG36 | 600 | 750 | 750 | 750 | [22] | 720 | **720** | +20 % |  |
| `sasrif_mp7` | MP7A1 | 900 | 950 | 950 | 950 | [23] | 900 | **900** | 0 | 1028 is the next even value up (+14 %). |
| `usrif_mp5_a3` | MP5A3 | 900 | 800 | 800 | 800 | [24] | 800 | **800** | -11 % |  |
| `rurif_bizon` | PP-19 Bizon (9x18) [INFERRED] | 900 | 650 | 700 | 750 | [25] | 720 | **720** | -20 % | About 680 with 9x18. |
| `usrif_fnscarl` | SCAR-L | 600 | 550 | 600 | 650 | [26] | 600 | **600** | 0 |  |
| `usrif_fnscarh` | SCAR-H (Special Forces) | 600 | 550 | 600 | 650 | [27] | 600 | **600** | 0 |  |
| `usrif_g3a3` | G3A3 | 600 | 500 | 550 | 600 | [28] | 553 | **553** | -8 % | Keeping 600 is also inside the real range. |
| `rulmg_pkm` | PKM | 450 | 650 | 650 | 750 | [29] [30] | 654 | **553** | +23 % | 654 is +45 % on a 45-damage gun. Veto candidate. |
| `rulmg_rpk74` | RPK-74 | 600 | 600 | 600 | 600 | [31] | 600 | **600** | 0 |  |
| `rulmg_rpk74_stationary` | RPK-74 (deployed) | 600 | 600 | 600 | 600 | [31] | 600 | **600** | 0 |  |
| `uslmg_m249saw` | M249 SAW | 900 | 725 | 800 | 1000 | [32] [33] | 800 | **800** | -11 % | 725 normal / 850 FN / up to 1000 on the adverse gas setting. |
| `uslmg_m249saw_stationary` | M249 SAW (deployed) | 900 | 725 | 800 | 1000 | [32] | 800 | **800** | -11 % |  |
| `ussht_jackhammer` | Pancor Jackhammer (prototype) | 300 | 240 | 240 | 240 | [34] | 240 | **240** | -20 % | Design figure. |

## Shot spacing of the recommended values (ticks per shot)

"4/5 (25% long)" means intervals of 4 and 5 ticks, 25 % of them 5. One tick is 33 / 17 / 8.3 / 4.2 ms.

| rpm | 30 Hz | 60 Hz | 120 Hz | 240 Hz |
|---|---|---|---|---|
| 240 | 7/8 (50% long) | 15 even | 30 even | 60 even |
| 553 | 3/4 (25% long) | 6/7 (51% long) | ~13 even | 26/27 (4% long) |
| 600 | 3 even | 6 even | 12 even | 24 even |
| 654 | 2/3 (75% long) | 5/6 (50% long) | ~11 even | ~22 even |
| 720 | 2/3 (50% long) | 5 even | 10 even | 20 even |
| 800 | 2/3 (25% long) | 4/5 (50% long) | 9 even | 18 even |
| 900 | 2 even | 4 even | 8 even | 16 even |

This branch follows the tick rate the build runs at; it does not set it.

## Weapons to keep as vanilla

| Group | Objects | Why |
|---|---|---|
| Pistols | uspis_92fs, uspis_92fs_silencer, chpis_qsz92, chpis_qsz92_silencer, rupis_baghira, rupis_baghira_silencer | Semi-auto; 600 is a click cap, not a cyclic rate. |
| Semi-auto rifles | ussni_m82a1 (450), rurif_dragunov, chsni_type88 | Semi-auto cap. |
| Bolt-action rifles | usrif_m24, gbrif_l96a1, ussni_m95_barret | Gameplay timing, not a cyclic rate. |
| Shotguns | usrif_remington11-87 (60), chsht_norinco982 (60), gbrif_benelli_m4 (300), chsht_protecta, rusht_saiga12 | Semi-auto or pump; the value is a balance cap. |
| Launchers | usrgl_m203, rurgl_gp25, rurgl_gp30, gbgr_sa80a2_l85, sasgr_fn2000, usatp_predator, chat_eryx, insgr_rpg | Single shot. |
| Grenades, mines, charges | ushgr_m67, hgr_smoke, nshgr_flashbang, sasrif_teargas, at_mine, usmin_claymore, c4_explosives, c4_detonator | Not a fire rate. |
| Tools and gadgets | medikit, ammokit, wrench, defibrillator, simrad, kni_knife, gasmask, nightvisiongoggles, ParachuteLauncher, nsrif_crossbow, nsrif_grapplinghook | Not a fire rate. |

## Stationary and vehicle guns (recommendation: keep vanilla for now)

Real rates are often several times the game value, so adopting them multiplies damage per second. Rates above
7200 rpm cannot fire at 120 Hz (one round per tick). Values above 1800 rpm are capped at 30 Hz. Fire sounds, network
load and projectile counts were not checked for high values. None of these are in the test files.

| Objects | Real gun | Vanilla | Real rate (rpm) | Sources | Even value if wanted | Comment |
|---|---|---|---|---|---|---|
| hmg_m2hb, hmg_m2hb_ammo | M2HB | 450 | 450-600 (typ. 450-575) | [35] | 514 | 450 is already inside the real range. |
| chhmg_kord | Kord | 450 | 600-750 | [36] | 654 | +45 % on a 100-damage gun. |
| chhmg_type85 | Type 85 12.7 mm | 450 | 650-700 | [37] | 654 | +45 % on a 100-damage gun. |
| m249saw_ammo | Mounted M249-type gun | 450 | see M249 | [32] | - | 450 in game; role unclear, keep. |
| Coaxial_browning | M240 [INFERRED] | 600 | 650-950 | [38] | 654 |  |
| Coaxial_mg_mec | PKT [INFERRED] | 600 | 700-800 | [30] | 800 |  |
| Coaxial_mg_china | Type 86 [INFERRED] | 600 | not found | - | - | Keep. |
| Firingport_M16, Firingport_AK | M16 / AK firing ports | 600 | see rifles | - | - | Keep 600. |
| PlaneMG | unknown | - | not found | - | - | Keep. |
| HMG_M134_Gun | M134 | 900 | 2000-6000 | [39] | 2400 | 2.7x vanilla. |
| she_littlebird_miniguns | M134 pods [INFERRED] | 600 | 2000-6000 | [39] | - | Keep; two barrels, high damage. |
| aas_phalanx | Phalanx (M61) | 900 | 3000 / 4500 | [40] | 3600 | 4x vanilla damage per second. |
| air_a10_avenger_firearm | GAU-8 | 900 | 3900 | [41] | 3600 | 4x vanilla. |
| F18_Autocannon, USAIR_F15_AutoCannon | M61A1 | 600 | 4000 / 6000 | [42] | 3600 | 6x vanilla. |
| Air_F35b_AutoCannon | GAU-22/A (game HUD says GAU-12/U) | 600 | up to 3300 | [43] | 2400 or 3600 | 4x to 6x vanilla. |
| ruair_mig29_30mmCannon, ruair_su34_30mmCannon, AIR_SU30MKK_30mmCannon | GSh-30-1 | 600 | 1500-1800 | [44] | 1440 or 1800 | 2.4x to 3x vanilla. |
| AIR_J10_Cannon | Type 23-3 [INFERRED] | 600 | about 3400 | [45] | 3600 | Weak source. |
| air_su39_Canon | GSh-30-2 | 450 | up to 3000 | [46] | 2400 | Weak source. |
| fantan_Autocannon | Type 23-2K [INFERRED] | 450 | about 1150 | [47] | 1200 | Weak source. |
| AHE_AH1Z_Gun | M197 | 600 | 730 +/- 50 | [48] | 720 | +20 %. |
| xpak_Apache_GunShot | M230 | 600 | 625 +/- 25 | [49] | 600 | Keep. |
| AHE_HAVOC_Gun, APC_BTR90__Barrel | 2A42 | 300 | low about 300, high 550 | [50] | 300 | Keep (low rate). |
| xpak_hind_GenericFireArm_MG | game HUD says 2A42 [INFERRED] | 600 | 300 / 550 | [50] | - | Keep. |
| AHE_Z10_Gun, che_wz11_Canons, she_ec635_Cannons | unclear | 600 | not found | - | - | Keep. |
| USAPC_LAV25_Barrel, USAAV_M6_Barrel | M242 | 225 | 100 / 200 (500 with stronger motor) | [51] | - | Keep 225. |
| APC_WZ551_Barrel | ZPT-90 25 mm | 180 | 100 / 200 | [52] | - | Keep 180. |
| AAV_TYPE95guns | PGZ95, 4 x 25 mm | 600 | 600-800 per barrel | [53] | - | Keep; barrel handling not checked. |
| AAV_TUNGUSKA_Gun | 2A38M, 2 guns | 600 | 1950-2500 per gun | [54] | - | Keep; barrel handling not checked. |
| Tank guns, artillery, TOW/HJ-8/missiles, bombs, flares, smoke, horns | - | - | not researched | - | - | Gameplay timers. Keep. |


## Sources

1. [Wikipedia M16](https://en.wikipedia.com/wiki/M16)
2. [US Army armorer supplement M16A2](https://docs.bartonccc.edu/infoserv/Tanner/Laptop%20Files/Unit%20Armorer%20Course/ARM%20COURSE%20SUPPL/Cycle%20of%20Function/M16A2.DOC)
3. [Wikipedia M4](https://en.wikipedia.com/wiki/M4A1)
4. [USMC training handout](https://www.trngcmd.marines.mil/Portals/207/Docs/FMTBE/Student%20Materials/FMST/Block1/106SO.pdf)
5. [Wikipedia AKM](https://en.wikipedia.com/wiki/AKM)
6. [Small Arms Survey AKM](https://www.smallarmssurvey.org/sites/default/files/SAS-weapons-assault-rifles-Kalashnikov-AKM.pdf)
7. [Small Arms Survey AK-100](https://www.smallarmssurvey.org/sites/default/files/SAS-weapons-assault-rifles-AK-100-series.pdf)
8. [Wikipedia AKS-74U](https://en.wikipedia.org/wiki/AKS-74U)
9. [weaponsystems.net AK-74](https://old.weaponsystems.net/weaponsystem/AA04%20-%20AK-74.html)
10. [Wikipedia QBZ-95](https://en.wikipedia.org/wiki/QBZ-95)
11. [Modern Firearms Type 85 SMG](https://modernfirearms.net/en/submachine-guns/china-submachine-guns/tip-85-eng/)
12. [weaponsystems.net Type 85 SMG](https://old.weaponsystems.net/weaponsystem/AA02%20-%20Type%2085.html)
13. [Australian Army DATE QBB-95](https://date.army.gov.au/node/555)
14. [weaponsystems.net FAMAS](https://old.weaponsystems.net/weaponsystem/AA04%20-%20FAMAS.html)
15. [FN Herstal P90 data sheet](https://fnherstal.com/app/uploads/sites/2/technical-data-fn-p90_0.pdf)
16. [Wikipedia HK21](https://www.wikiwand.com/en/Heckler_%26_Koch_HK21)
17. [Small Arms Review HK21](https://smallarmsreview.com/?p=899)
18. [Wikipedia HK33 family](https://www.wikipedia.org/wiki/HK33)
19. [British Army SA80](https://www.army.mod.uk/learn-and-explore/equipment/small-arms-and-support-weapons/sa80-individual-weapon)
20. [Army Technology SA80 A2](https://www.army-technology.com/projects/sa80-a2-l85-assault-rifle/)
21. [Wikipedia F2000](https://en.wikipedia.com/wiki/F2000)
22. [Heckler & Koch G36](https://www.heckler-koch.com/en/Products/Military%20and%20Law%20Enforcement/Assault%20rifles/G36)
23. [Heckler & Koch MP7](https://www.heckler-koch.com/en/Products/Military%20and%20Law%20Enforcement/Submachine%20guns/MP7)
24. [Small Arms Survey MP5](https://www.smallarmssurvey.org/sites/default/files/SAS-weapons-sub-machine-guns-Heckler-Koch-MP5.pdf)
25. [Wikipedia PP-19 Bizon](https://en.wikipedia.org/wiki/PP-19_Bizon)
26. [Army Recognition SCAR-L](https://armyrecognition.com/military-products/army/weapons/assault-rifles/assault-rifle-5-56mm-caliber-fn-herstal-scar-l)
27. [FN Herstal SCAR-H data sheet](https://fnherstal.com/app/uploads/technical-data-fn-scar-h-mk2-2.pdf)
28. [Small Arms Survey G3](https://www.smallarmssurvey.org/sites/default/files/SAS-weapons-rifles-Heckler-Koch-G3.pdf)
29. [Modern Firearms PK/PKM](https://modernfirearms.net/machine/rus/kalashnikov-pk-pkm-e.html)
30. [Wikipedia PK](https://wikipedia.com/wiki/PKTM)
31. [Wikipedia RPK-74](https://en.wikipedia.org/wiki/RPK-74)
32. [FM 3-22.68 (GlobalSecurity)](https://www.globalsecurity.org/military/library/policy/army/fm/3-22-68/c01.htm)
33. [FAS M249](https://man.fas.org/dod-101/sys/land/m249.htm)
34. [Wikipedia Pancor Jackhammer](https://en.wikipedia.org/wiki/Pancor_Jackhammer)
35. [General Dynamics M2HB](https://www.gd-ots.com/wp-content/uploads/2017/11/M2HB-50-Caliber-Heavy-Machine-Gun.pdf)
36. [Rosoboronexport Kord](https://roe.ru/en/production/land-forces/small-arms-sv/machine-guns-sv/kord-12-7mm-hmg/)
37. [Modern Firearms Type 85 HMG](https://modernfirearms.net/en/machineguns/china-machineguns/tip-85-12-7mm-eng/)
38. [GlobalSecurity M240](https://www.globalsecurity.org/military/systems/ground/m240g-specs.htm)
39. [Wikipedia M134](https://wikipedia.com/wiki/M134)
40. [Wikipedia Phalanx](https://en.wikipedia.org/wiki/Phalanx_CIWS)
41. [Wikipedia GAU-8](https://en.wikipedia.org/wiki/GAU-8_Avenger)
42. [Wikipedia M61](https://en.wikipedia.org/wiki/M61_Vulcan)
43. [General Dynamics GAU-22/A](https://www.gd-ots.com/wp-content/uploads/2017/11/GAU-22-A.pdf)
44. [Wikipedia GSh-30-1](https://en.wikipedia.org/wiki/Gryazev-Shipunov_GSh-30-1)
45. [War Thunder wiki Type 23-3 (game source)](https://wiki.warthunder.com/Type_23-3_(23_mm))
46. [Wikipedia GSh-30-2](https://en.wikipedia.com/wiki/GSh-30-2)
47. [War Thunder wiki Type 23-2K (game source)](https://old-wiki.warthunder.com/Type_23-2K_(23_mm))
48. [Wikipedia M197](https://EN.wikipedia.com/wiki/M197)
49. [Wikipedia M230](https://en.wikipedia.org/wiki/M230_chain_gun)
50. [Wikipedia 2A42](https://en.wikipedia.org/wiki/Shipunov_2A42)
51. [Northrop Grumman M242](https://NorthropGrumman.com/-/media/wp-content/uploads/M242-25mm-Bushmaster-Chain-Gun.pdf)
52. [Army Guide ZSL92](https://www.army-guide.com/eng/product1860.html)
53. [Army Technology PGZ95](https://www.army-technology.com/projects/pgz95-spaaa-system/)
54. [Army Guide 2A38M](https://army-guide.com/eng/product3221.html)
