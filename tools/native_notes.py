"""What a person found out about single functions and variables, by reading the game's code.

Only things that the code shows are written here. "Changes your save" marks functions the plugin
refuses while ProtectSave is on. Cars count from 0 unless a note says otherwise, and car 0 is you
in the single-player game.
"""

NOTES = {
    "Amax.StartTheRace": "Sends the message that starts the race.",
    "Amax.EnableAIControl": "true hands car 0 to the computer driver. false does nothing, so there is no way back except a restart.",
    "Amax.RepairVehicle": "The game calls it for the winner's car after a multiplayer race. It gives no health back; firing the power-up Repair does. Only in a race.",
    "Amax.DisableCarControls": "Takes the controls away from the cars, as before a start. Only in a race.",
    "Amax.RestartCarsToStartPositions": "Puts all cars back on the starting grid. Only in a race.",
    "Amax.SpectateVehicle": "Lets the camera follow the car with this index. The index of your own car brings it back. Only in a race.",
    "Amax.CanSpectateVehicle": "true when the camera may follow that car.",
    "Amax.SetGlobalFade": "Sets the strength of the full-screen fade.",
    "Amax.GetNumVehicles": "How many cars are in the race. In the menus it is 1, for the car in the background.",
    "Amax.GetPlayerVehicleIndex": "Which car a local player drives. Players count from 0 here: the game's own scripts pass 0.",
    "Amax.SP_StreetRaceState": "In a single-player race, the second result is your position. The first is the text for the lights it earns.",
    "Amax.GetRevs01": "Engine speed of a local player, from 0 to 1. Players count from 1.",
    "Amax.GetDrivingAssists": "Two true/false values for a local player. Players count from 1.",
    "Amax.GetComboTimer": "The running combo timer of a local player; 0 when there is none.",
    "Amax.EndWreckedEffect": "Ends the wrecked view and its camera effect.",
    "Amax.GetSetDebugDevMode": "Returns the developer mode, after setting it when you pass true or false.",
    "Amax.UseDebugHud": "true when the debug HUD is on.",
    "Amax.SendMessage": "Sends one of the game's internal messages by its number. Unknown numbers do nothing.",
    "Amax.StartPhotoCam": "Switches to the photo mode camera.",
    "Amax.EndPhotoCam": "Leaves the photo mode camera.",
    "Amax.SkipCutscene": "Ends the running cut scene.",
    "Amax.FadeDownIngameAudio": "Fades the sounds of the race out.",
    "Amax.FadeUpIngameAudio": "Fades the sounds of the race in again.",
    "Amax.SetNumViewports": "Splits the picture into this many views. Only in a race.",
    "Amax.LoadCar": "Loads a car into the garage scene by its id in the game's data.",
    "Amax.GetLevelData": "The settings of the current race: route, race mode, number of cars, laps...",
    "Amax.IsGamePaused": "true while the game is paused.",
    "Amax.SetupDebugRace": "Prepares a race from a table with EventID, Vehicle, Difficulty, PickupSlots...",
    "Amax.UnlockViperCheat": "Changes your save.",
    "Amax.SetDLCUnlocked": "Changes your save.",
    "SinglePlayer.AddToTotalFans": "Adds the fans of the current race to your total. Changes your save.",
    "SinglePlayer.DebugRankUp": "Raises your fans to the next rank. Changes your save.",
    "SinglePlayer.DebugCompleteEvent": "Marks an event as completed. Changes your save.",
    "SinglePlayer.DebugClear": "Changes your save.",
    "SinglePlayer.CompleteEvent": "Changes your save.",
    "SinglePlayer.NewSaveGame": "Starts a new career in the current profile. Changes your save.",
    "SinglePlayer.ClearUnlocks": "Changes your save.",
    "GameProfile.DeleteSaveGame": "Deletes the save game. Changes your save.",
    "GameProfile.ClearGameProfile": "Empties a profile. Changes your save.",
    "GameProfile.RaceBookUnlockApp": "Changes your save.",
    "NetServices.ResetMultiplayerProfile": "Changes your save.",
    "NetServices.ApplyDownloadedProfile": "Changes your save.",
    "UISystem.PlaySound": "Plays a menu sound: one of UIEnums.SoundEffect.",
    "UISystem.LoadLuaScript": "Runs one of the scripts packed in the game, for example \"Screens\\\\GuiBank.lua\".",
    "UIScreen.SetNextScreen": "Opens another menu screen, given by its script file.",
    "UIScreen.GetCurrentScreen": "The script file of the screen that is open.",
    "UIButtons.AddButton": "Creates a text, picture or button on the current screen from a table that describes it.",
    "Debug.Print": "Does nothing in the shipped game; the plugin's print() writes to the console.",

    "Perks.Gift.Any.GrantPerk": "Gives the power-up chosen in Perks.Gift.Any.Type to the car Perks.Gift.Any.VehicleIndex.",
    "Perks.Gift.Any.FirePerk": "Gives the same power-up and fires it at once.",
    "Perks.Gift.Any.VehicleIndex": "The car the other Perks.Gift.Any values are about.",
    "Perks.Gift.Any.Level": "How many of them GrantPerk and FirePerk give at once.",
    "Perks.Gift.Any.Replenish": "true: the car Perks.Gift.Any.VehicleIndex keeps its power-ups when it fires them.",
    "Perks.Nitrous.Debug.SavePosition": "Remembers where car 0 is.",
    "Perks.Nitrous.Debug.LoadPosition": "Puts car 0 back to the remembered place, with the speed Perks.Nitrous.Debug.VehicleSpeed.",
    "Vehicle.Components.Damage.RepairDamage": "Repairs the car Vehicle.Components.Damage.VehicleIdx.",
    "Vehicle.Components.Damage.ApplyDamage": "Should damage the car Vehicle.Components.Damage.VehicleIdx, but no health was lost when it was tried.",
    "Vehicle.Components.Damage.VehicleIdx": "The car for RepairDamage and ApplyDamage. Counts from 1.",
    "Vehicle.Components.HandOfGod.TriggerHandOfGod": "Puts car 0 back on the road, as after driving off the track.",
    "CutScene.General.ExitCutScene": "Ends the running cut scene.",
    "Camera2.GameSpeedScale": "The race runs on another clock and takes no notice. For slow motion use the plugin's game_speed().",
    "Camera2.CameraChoice": "The camera in use; GameFeed is the normal one. The shipped game ignores a change by itself, the plugin passes it on.",
    "GameSys.Debug.KeyCombos": "true switches the developers' gamepad shortcuts on, for example the one for the fly camera.",
    "AmaxAI.DontUsePickups": "true: the computer drivers leave the power-ups alone.",
    "Vehicle.Gravity": "How hard cars are pulled down. -9.8 is the real world.",
    "Vehicle.MaxLinearSpeedMph": "No car goes faster than this.",
    "Cheats.NumEventLaps": "Laps of the next event; 0 leaves the event's own number.",
    "Game.Debug.NumAdditionalCars": "Extra cars in a race that scripts set up. A career race takes no notice.",
    "Game.SlowDownTimeScale": "How slow the developers' slow motion is.",
    "Game.DevMode": "The developers' mode.",
    "SinglePlayer.RankUp": "Changes your save.",
    "SinglePlayer.UnlockAllCars": "Raises your fans to the highest rank. Changes your save.",
    "SinglePlayer.CompleteAllTiers": "Changes your save.",
    "Cheats.DebugLoad": "Loads debug_save.amax over the running career. Changes your save.",
    "Achievements.CompleteAchievement": "Changes your save.",
    "Achievements.CompleteSticker": "Changes your save.",
    "Achievements.AddStickerProgress": "Changes your save.",
    "Multiplayer.PrimaryProfile.OverrideFans": "Changes your save.",
    "Multiplayer.Challenges.AddToChallenge": "Changes your save.",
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

# These only remember a value that nothing in the shipped game looks at, so using them does nothing.
WITHOUT_EFFECT = {
    "UIButtons.SetInGame", "Profile.AllowProfileChanges", "Profile.SetGameInviteMode", "Profile.LockToPad",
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


def changes_save(name):
    return "Changes your save" in NOTES.get(name, "")


def note_of(name, tags=()):
    """The note without what the marks "save" and "race" say already."""
    note = NOTES.get(name, "").replace("Changes your save.", "")
    return (note.replace("Only in a race.", "") if "race" in tags else note).strip()
