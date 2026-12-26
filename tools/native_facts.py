"""What the tools can't read from the game's code by themselves, found out by a person. The descriptions of the functions and
variables are in natives/descriptions.
"""

# The plugin refuses these while ProtectSave is on.
CHANGES_SAVE = {
    "Amax.UnlockViperCheat", "Amax.SetDLCUnlocked",
    "SinglePlayer.AddToTotalFans", "SinglePlayer.DebugRankUp", "SinglePlayer.DebugCompleteEvent", "SinglePlayer.DebugClear",
    "SinglePlayer.CompleteEvent", "SinglePlayer.NewSaveGame", "SinglePlayer.ClearUnlocks",
    "GameProfile.DeleteSaveGame", "GameProfile.ClearGameProfile", "GameProfile.RaceBookUnlockApp",
    "NetServices.ResetMultiplayerProfile", "NetServices.ApplyDownloadedProfile",
    "Profile.StartAsyncDelete", "Multiplayer.LegendModeReset",
    # commands
    "SinglePlayer.RankUp", "SinglePlayer.UnlockAllCars", "SinglePlayer.CompleteAllTiers", "Cheats.DebugLoad",
    "Achievements.CompleteAchievement", "Achievements.CompleteSticker", "Achievements.AddStickerProgress",
    "Multiplayer.PrimaryProfile.OverrideFans", "Multiplayer.Challenges.AddToChallenge",
}

# These were tried in the running game (24 December 2026) and did what they should.
TRIED = {
    "Amax.GetNumVehicles", "Amax.GetPlayerVehicleIndex", "Amax.GetGameMode", "Amax.IsGamePaused", "Amax.GetRevs01",
    "Amax.SP_IsStreetRace", "Amax.SP_StreetRaceState", "Amax.GetLevelData", "Amax.GetSpectateVehicleData",
    "Amax.SpectateVehicle", "Amax.StartPhotoCam", "Amax.EndPhotoCam", "UIScreen.GetCurrentScreen",
    "Perks.Gift.Any.GrantPerk", "Perks.Gift.Any.FirePerk", "Perks.Gift.Any.Type", "Perks.Gift.Any.VehicleIndex",
    "Perks.Gift.Any.Replenish", "Perks.Nitrous.Debug.SavePosition", "Perks.Nitrous.Debug.LoadPosition",
    "Vehicle.Gravity", "Cheats.NumEventLaps", "Camera2.CameraChoice",
}

# These only remember a value that nothing in the shipped game looks at, or do nothing on a PC.
WITHOUT_EFFECT = {
    "UIButtons.SetInGame", "Profile.AllowProfileChanges", "Profile.SetGameInviteMode", "Profile.LockToPad", "Profile.StoreDeviceId",
    "Debug.BeginNamedEvent", "GameProfile.CreateEvent", "UIHardware.ShowFriends360", "UIHardware.ShowParty360",
    "UISystem.LaunchXboxGuide",
    "Perks.FakePhysics.Testing.SaveCarState", "Perks.FakePhysics.Testing.LoadCarState",
    "Perks.FakePhysics.Testing.SaveAllCarStates", "Perks.FakePhysics.Testing.LoadAllCarStates",
    "Perks.FakePhysics.Testing.Start", "Perks.FakePhysics.Testing.LoadAndStart",
    "RLC.EnableAllVehicles", "RLC.DisableAllVehicles",
    "RLC.DebugCamera.QuickFireMode.EnableAllVehicles", "RLC.DebugCamera.QuickFireMode.DisableAllVehicles",
    "Camera2.DebugTools.SetPosition", "Camera2.DebugTools.PositionLog.Reset",
    "Camera2.DebugTools.PositionLog.ExportAffectEffects", "Camera2.DebugTools.PositionLog.ExportMaya",
    "DialogueManager.PlayAll",
}

ONLINE_LIBRARIES = {"NetRace", "NetParty", "NetServices", "LSP", "Multiplayer", "FriendDemand"}
ONLINE_WORDS = ("twitter", "tweet", "facebook", "scoreboard", "leaderboard", "friend", "gamer card", "invite", "online")

# What a function returns, where the code that puts it together stands in another function.
RETURNS = {
    "Amax.ChangeUiCamera": [], "Amax.FillStreamer": [], "Amax.GetRecommendedVehicles": [], "Amax.GetReplayFilesFromHDD": [],
    "Amax.IsCodeValid": [], "Amax.SetEditCutsceneIndex": [], "Amax.SetLoadReplayIndex": [],
    "Amax.GetCurrentDebugEventID": ["number"] * 6,
    "Amax.GetGameModeVideoFile": ["string", "boolean", "boolean"], "Amax.GetUnlocksVideoFile": ["string", "boolean", "boolean"],
    "GameProfile.DoesSaveGameExist": ["boolean"], "GameProfile.IsSaveGameValid": ["boolean"],
    "Multiplayer.CanChooseMods": ["boolean"], "Multiplayer.CanChooseVehicles": ["boolean"],
    "Multiplayer.GetLobbyPlayerCar": ["table or nil"], "Multiplayer.GetLobbySlots": ["table or nil"],
    "Multiplayer.GetRacePreviewData": ["table or nil"],
    "NetRace.EnoughPlayersFound": ["boolean"], "NetRace.IsFirstRace": ["boolean"], "NetRace.IsPrivateGame": ["boolean"],
    "NetRace.IsTeamGame": ["boolean"], "NetRace.MaxPlayersFound": ["boolean"], "NetRace.MaxPlayerCount": ["number"],
    "NetServices.CheckAccountDetails": ["number"], "NetServices.StartProfileDowload": ["number"],
    "UIButtons.GetSelection": ["number", "number"], "UISystem.GetMouseState": ["boolean", "number", "number"],
} | {f"SinglePlayer.{name}": ["table or nil"] for name in (
    "BossInfo", "EventInfo", "GameInfo", "ModInfo", "ProcessUnlocks", "RankInfo", "TierInfo", "UpcomingUnlocks", "VehicleInfo",
    "VehicleUnlocks")}

# The names in the tables they return, for the same reason. Names of tables inside these tables are among them.
FIELDS = {
    "Amax.GetAnimatedCameraParams": "time t0px t0py t1px t1py px py sx sy anim forwards",
    "Amax.GetControllerConfigs":
        "name ButtonsA ButtonsB ButtonsX ButtonsY ButtonsLT ButtonsRT ButtonsLB ButtonsRB ButtonsLThumb "
        "ButtonsRThumb",
    "Amax.GetOptionsDefaults":
        "gamma difficulty auto_pickup ctrl_index camera_index quality fx_vol music_type music_vol voice_vol "
        "menu_vol output room dynamic music_mode lfe speaker_fl speaker_fr speaker_rr speaker_rl",
    "Amax.GetSpectateVehicleData": "rank legend join_ref team ai_driver ai_avatar_id mods type category",
    "Amax.GetWreckerModLoadout": "wrecker mods type category",
    "Amax.Options":
        "gamma resolution aa fullscreen vsync graphics_quality difficulty auto_pickup ctrl_index camera_index "
        "quality fx_vol music_type music_vol voice_vol menu_vol output room dynamic music_mode lfe speaker_fl "
        "speaker_fr speaker_rr speaker_rl",
    "Amax.SP_GetCharacterFromVehicle": "id avatar name",
    "Amax.UpdateAccountDetails": "Username Password",
    "Amax.UpdateCustomKeyboardControls":
        "IsCustom Throttle Brake EBrake ChangeView RearView Pause SwitchPerk Fire Drop PowerUpFwd PowerUpBwd "
        "SteerLeft SteerRight",
    "GameData.GetEvent":
        "event_tag event_id event_name route_tag route_id route_name route_type city_tag city_id city_name "
        "city_icon_name",
    "GameData.GetVehicle":
        "id class tag name name_full icon sheet acceleration speed stability difficulty strength style respray "
        "man_tag man_name man_texture man_texture_square ability has_parent",
    "GameData.POBGetUpcomingAchievements":
        "stickers achievement_location description sticker_progress progress goal sticker_index",
    "Multiplayer.GetAbilityLoadouts": "index slots name desc icon_name type pack empty can_use",
    "Multiplayer.GetCarChallengeRewards": "repeat_offender winner",
    "Multiplayer.GetCarChallenges":
        "id can_respray name texture texture_square icon sheet unlocked rank_needed progress complete "
        "repeat_offender type tier tiers winner",
    "Multiplayer.GetChallenges": "type tier tiers progress complete",
    "Multiplayer.GetCurrentLoadout": "type slots icon_name pack empty",
    "Multiplayer.GetCustomRaceSettings":
        "game_mode city_id route_id laps time class damage respawn timeout mods upgrades lock_host ai ai_padding "
        "handicap random_powerups powerup_respawn powerups _handle",
    "Multiplayer.GetGarage": "cars rank garage team_restrictions",
    "Multiplayer.GetLobbyPlayerCar": "id random icon_sheet icon_name colour_man colour",
    "Multiplayer.GetLobbySlots": "empty ref racing local_player rank legend party_host party_member team",
    "Multiplayer.GetProgressionForRace":
        "level legend previous_level level_ups fans previous_fans maxed unlocks abilities name desc slot icon "
        "sheet cars id packs features playlists texture upgrades challenge tier type",
    "Multiplayer.GetProgressionForRank": "unlocks abilities name icon sheet cars packs features",
    "Multiplayer.GetRaceChallengesCompleteFans":
        "numFans ChallengeName ChallengeReward Reward Type Tier VehicleId Total_Fans",
    "Multiplayer.GetRacePreviewData": "players_loading players_racing loading",
    "Multiplayer.GetRaceResults":
        "num_players player_index standings racing finished timeout join_ref rank legend vehicle_index ai_driver "
        "ai_avatar_id",
    "Multiplayer.GetUnlocksForLevel": "abilities name icon cars packs",
    "Multiplayer.POBGetPlaylistUnlocks": "playlists name description filename icon sheet",
    "Multiplayer.POBProgressionForRank":
        "unlocks abilities name description icon sheet category cars id style class name_full packs features",
    "Multiplayer.VehiclesFinished": "num_players player list index state join_ref",
    "SinglePlayer.BossInfo":
        "index id name bio unlocked defeated demands kind complete progress target value vehicle_id "
        "vehicle_ability",
    "SinglePlayer.EventInfo":
        "kind event eventId unlocked new state difficulty lastVehicle totalStars maxStars fanParBest fanParTarget "
        "fanParComplete pointsBest timeBest fanRunComplete tier tierId restriction carClass description carList",
    "SinglePlayer.GameInfo":
        "rank rankProgress fans totalStars maxStars lastVehicle lastSessionTier lastSessionBossUnlocked "
        "lastSessionBossDefeated lastSessionRankedUp",
    "SinglePlayer.ModInfo": "id method bossId order rank fans unlocked new",
    "SinglePlayer.ProcessUnlocks": "kind tierId tier bossId eventId event boss rank vehicleId method modId",
    "SinglePlayer.RankInfo": "index name fans vehicles mods",
    "SinglePlayer.TierInfo":
        "tier tierId name unlocked starRequirement totalStars maxStars availableStars new events containsNewEvents "
        "incompleteEvents bossId",
    "SinglePlayer.UpcomingUnlocks":
        "kind bossId tier tierId score lightsNeeded rank current_fans next_rank_fans previous_rank_fans",
    "SinglePlayer.VehicleInfo": "id method bossId order rank fans unlocked new",
    "SinglePlayer.VehicleUnlocks": "unlocks cars id",
}

# The names in the tables they take.
OPTIONS = ("gamma graphics_quality resolution fullscreen aa vsync difficulty auto_pickup ctrl_index camera_index quality fx_vol "
           "music_type music_vol voice_vol menu_vol output room dynamic music_mode lfe speaker_fl speaker_fr speaker_rr speaker_rl")
WANTS = {
    "Amax.Options": OPTIONS,
    "Amax.UpdateAudioOptions": OPTIONS,
    "Amax.UpdateGraphicsOptions": OPTIONS,
    "Amax.UpdateAccountDetails": "Username Password License",
    "Amax.UpdateCustomKeyboardControls": FIELDS["Amax.UpdateCustomKeyboardControls"],
    "Amax.SetPhotoFilters": "brightness contrast saturation hint_amount shutter_angle max_shutter_angle idepth aperture",
}

# Values to try, where the first best one would show little. Others stand in the descriptions ("Try 5.").
EXAMPLES = {"Camera2.CameraChoice": "FlyCamera", "Perks.Gift.Any.Type": "Shunt"}
