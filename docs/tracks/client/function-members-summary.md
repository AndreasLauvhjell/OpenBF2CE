# Residual function members

The frozen scope is the 621 rows left by the first function-kind audit. Member shapes use independently decoded original bytes in both PEs. A caller context is a reading hint, never a tie. Constructor/destructor candidates remain on the hand list until member order and base cleanup have been checked against source. Unobservable widths remain explicit.

| Rule | Candidates | Approved | Hold-out positive / abstain |
| --- | ---: | ---: | --- |
| hand:copy-range-refcount-v1 | 1 | 1 | 0 / 0 |
| hand:deque-growmap-v1 | 1 | 1 | 0 / 0 |
| hand:destroy-range-refcount-v1 | 1 | 1 | 0 / 0 |
| hand:destroy-range-string-vector-v1 | 1 | 1 | 0 / 0 |
| hand:destroy-range-vector-v1 | 1 | 1 | 0 / 0 |
| hand:destroy-range-vector-vector-v1 | 1 | 1 | 0 / 0 |
| hand:list-clear-string-v1 | 1 | 1 | 0 / 0 |
| hand:list-erase-plain-v1 | 1 | 1 | 0 / 0 |
| hand:list-tidy-plain-v1 | 1 | 1 | 0 / 0 |
| hand:list-tidy-string-v1 | 1 | 1 | 0 / 0 |
| hand:vector-tidy-plain-v1 | 1 | 1 | 0 / 0 |
| list-erase-value-v1 | 2 | 2 | 2 / 38 |
| list-resize-plain-v1 | 2 | 2 | 2 / 38 |
| tree-destroy-value-v1 | 3 | 3 | 3 / 37 |
| tree-tidy-v1 | 11 | 11 | 11 / 29 |
| vector-resize-value-v1 | 2 | 2 | 2 / 38 |
| vector-tidy-v1 | 7 | 7 | 7 / 33 |

Each general rule has a separate 40-row hold-out, with seeds starting at 16016. A positive population smaller than 40 is reviewed in full and supplemented with abstentions for that rule to reach 40 distinct rows. An abstention supplies no classification; a row can be a positive for a different rule. [Individual decisions](../../../tools/tracks/fixtures/function-member-holdout.csv). The single-positive shapes are byte-bound hand classifications, labelled `hand:`; their own seeds are not presented as independently validated rules. [Hand decisions](../../../tools/tracks/fixtures/function-member-hand.csv).

| Frozen 621-row scope | Before | After |
| --- | ---: | ---: |
| New standard-library classifications | 0 | 38 |
| Direct source ties | 0 | 561 |
| Residual hand list, including unidentified special members | 621 | 22 |

An original-byte SafeSEH scan checked 863 EH3 dispatchers. Their unwind-action entries are all zero; none of the 1,008 exported catch targets is in this scope. The other SafeSEH entry, 0x0083D492, imports MSVCR71!_except_handler3. No exception-fragment classification was added. This does not infer an unknown class or member type.

| Remaining area | Rows | Entries |
| --- | ---: | --- |
| Unresolved area | 11 | 0x00595B40, 0x0070DDD0, 0x007F44B0, 0x007F4D80, 0x008222B0, 0x0083D82B, 0x0083DA7D, 0x0083DAA1, 0x0083DB55, 0x0083DB68, 0x0083DB99 |
| 0x008E5FB0 | 1 | 0x00596F90 |
| 0x008F8788 | 1 | 0x006153D0 |
| BF2EngineSetup;BF2Render | 1 | 0x0054CD80 |
| DifFontMetadata;SeatInformationConsole;audioSettings.provider;audioSettings.soundQuality;bf2Engine.playMovie;chat.sayAll;chat.sayTeam;commanderInterface.selectOrder;commanderInterface.setStringMap;commanderMenu.sendRadioMessage;dice::hfe;dice::hfe::GameServer;dice::hfe::ai;dice::hfe::animationTools;dice::hfe::io;dice::hfe::io::OldConsole;dice::hfe::world;gameServerSettings.setAdminScript;gameServerSettings.setCommunityLogoURL;gameServerSettings.setDemoDownloadURL;gameServerSettings.setDemoHook;gameServerSettings.setDemoIndexURL;gameServerSettings.setGameMode;gameServerSettings.setInterfaceIP;gameServerSettings.setPassword;gameServerSettings.setServerName;gameServerSettings.setSponsorLogoURL;gameServerSettings.setSponsorText;gameServerSettings.setVoipServerRemoteIP;gameServerSettings.setVoipSharedPassword;generalSettings.addFavouriteServer;generalSettings.addServerHistory;generalSettings.setBFTVSaveDirectory;generalSettings.setPlayedVOHelp;generalSettings.setServerFilter;generalSettings.setSortKey;globalSettings.setDefaultUser;globalSettings.setNamePrefix;hapticSettings.addWeaponClassMap;hudBuilder.addNodeVariableMoveShowEffect;hudBuilder.addObjectMarkerNodeLockTextNode;hudBuilder.addTransformListNode;hudBuilder.createBarNode;hudBuilder.createButtonNode;hudBuilder.createCompassNode;hudBuilder.createEditNode;hudBuilder.createHoverNode;hudBuilder.createListNode;hudBuilder.createMapNode;hudBuilder.createMiniMapNode;hudBuilder.createObjectMarkerNode;hudBuilder.createObjectSelectionNode;hudBuilder.createOccupiedNode;hudBuilder.createPictureNode;hudBuilder.createSliderNode;hudBuilder.createSplitNode;hudBuilder.createTextNode;hudBuilder.createTileNode;hudBuilder.createTransformListNode;hudBuilder.createTransformNode;hudBuilder.searchNodes;hudBuilder.setActiveObject;hudBuilder.setBarNodeTexture;hudBuilder.setBarNodeValueVariable;hudBuilder.setBarNodeVariableTexture;hudBuilder.setButtonNodeAltConCmd;hudBuilder.setButtonNodeConCmd;hudBuilder.setButtonNodeFunction;hudBuilder.setButtonNodeTexture;hudBuilder.setCPFont;hudBuilder.setCompassNodeSnapTexture;hudBuilder.setCompassNodeTexture;hudBuilder.setCompassNodeValueVariable;hudBuilder.setCompassNodeVariableTexture;hudBuilder.setEditNodeFont;hudBuilder.setListNodeConCmd;hudBuilder.setListNodeFont;hudBuilder.setNodeAlphaVariable;hudBuilder.setNodeLogicShowVariable;hudBuilder.setNodePosVariable;hudBuilder.setNodeRGBVariables;hudBuilder.setNodeShowVariable;hudBuilder.setObjectMarkerNodeLockText;hudBuilder.setObjectMarkerNodeTexture;hudBuilder.setOccupiedNodePosVariable;hudBuilder.setPictureNodeAlphaMask;hudBuilder.setPictureNodeRotateVariable;hudBuilder.setPictureNodeTexture;hudBuilder.setPictureNodeVariableTexture;hudBuilder.setSliderNodeChild;hudBuilder.setSliderNodeData;hudBuilder.setTextNodeOutLine;hudBuilder.setTextNodeString;hudBuilder.setTextNodeStringVariable;hudBuilder.setTextNodeStyle;hudBuilder.setTranformListNodePosVariable;hudItems.setBool;hudItems.setFloat;hudItems.setString;hudManager.addTextureAtlas;hudManager.setMouseTextureArtillery;hudManager.setMouseTextureCancel;hudManager.setMouseTextureEmpty;hudManager.setMouseTextureFull;hudManager.setMouseTextureSupply;hudManager.setMouseTextureUAV;ingameHelp.showIngameHelp;localProfile.addDemoBookmark;menuTeamManager.addKit;menuTeamManager.addTeam;menuTeamManager.addWeapon;objectTemplate.collisionMesh;objectTemplate.engineName;objectTemplate.seatAnimationSystem;objectTemplate.soundFilter;profile.activateCharacterProfile;profile.activatePlayerProfile;profile.activeCharacterProfile;profile.activeMod;profile.activePlayerProfile;profile.addCharacterProfile;profile.addModSetting;profile.createPlayerProfile;profile.getIndexForKit;profile.playerName;profile.setIndexForKit;profile.tagIcon;profile.tagText;radioInterface.selectOrder;radioInterface.setStringMap;radioVehicleInterface.selectOrder;radioVehicleInterface.setStringMap;squadInterface.selectOrder;squadInterface.setStringMap;squadLeaderInterface.selectOrder;squadLeaderInterface.setStringMap;swiffHost.addAward;swiffHost.addCredit;swiffHost.addGameMode;swiffHost.addRank;swiffHost.loadImage;videoSettings.setAntialiasing;videoSettings.setResolution | 1 | 0x004021D0 |
| Game/DemoRecorder | 1 | 0x004023A0 |
| Game/Main | 1 | 0x00444B40 |
| GameLogic | 1 | 0x004EEB30 |
| IO/Input | 1 | 0x00402730 |
| ObjectManager | 1 | 0x00723770 |
| dice::hfe::VoipServerConnection | 1 | 0x005B3720 |
| dice::hfe::world::Soldier | 1 | 0x005A5E80 |
