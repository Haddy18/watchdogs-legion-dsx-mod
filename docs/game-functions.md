# Funciones del juego que existen (build 1.5.6)

Lista del barrido de arranque del mod (`scan:` en `%LOCALAPPDATA%\wdlegion-hook.log`,
fichero `wdlegion-scan.txt`). Son globales de Lua que el juego tiene de verdad.
Total: 1206 globales; 192 funciones y 3 tablas llevan arma, municion, apuntado,
objeto o jugador en el nombre.

## Tablas

- `_G.CBuddyAIManager`
- `CBuddyAIManager`
- `package.preload`

## Funciones

- `AbortAICmdStandAndShoot`
- `AddItem`
- `AddPhotoDetectionTarget`
- `AddPhotoDetectionTargetEntity`
- `AddPhotoDetectionTargetEntityList`
- `AddTarget`
- `AgentDrawWeapon`
- `AgentDrawWeaponShootingType`
- `AgentDrawWeaponType`
- `AgentHasItemInMainHand`
- `AllowWeaponPickup`
- `BegingHumanProjectileThrowStateMonitoring`
- `CBuddyAIManager_GetInstance`
- `ClearGPS3DTarget`
- `ClearItem`
- `CollectibleGetItemCount`
- `DisableWeaponDrop`
- `EnabledLockOnAssistanceTarget`
- `EnableScriptedHackHandler`
- `EnableWeaponDrop`
- `EndHumanProjectileThrowStateMonitoring`
- `EquipItem`
- `EquipWolfskinItemOnEntity`
- `GetDiamondPackageTargetId`
- `GetItemCount`
- `GetItemCountAtWheelPos`
- `GetItemId`
- `GetLayerNameFromProgressionLayerItem`
- `GetProjectileItemId`
- `GetTriggerComponentContacts`
- `HideCameraClippedEntity`
- `HideEquippedItemUIElement`
- `InventoryWheel_DisableDefaultActionMap`
- `InventoryWheel_EnableDefaultActionMap`
- `IsDrawingWeapon`
- `IsInventoryItemInWheel`
- `IsInventoryWeaponInLoadout`
- `IsLookAtTriggerInsideFOV`
- `IsTargetEntityTagged`
- `ModifyBulletsInClip`
- `PreventWeaponPickup`
- `RegisterAmmoCountBelowThresholdCallback`
- `RegisterMobTarget`
- `ReinforcementSetReinforcementTarget`
- `ReinforcementTriggerScriptedFlee`
- `ReloadMediaSystemService`
- `ReloadWeaponPlayer`
- `RemoveAmmoCountBelowThresholdCallback`
- `RemoveDataDriveItem`
- `RemoveItem`
- `RemovePhotoDetectionTarget`
- `RemoveTarget`
- `RequestPlayTrigger`
- `ResetScriptedHackHandler`
- `ResetWolfskinItemOnEntity`
- `SelectReadyToDrawWeapon`
- `SendAICmdSetCombatTarget`
- `SendAICmdStandAndShoot`
- `SendAICommand_Aim`
- `SendAICommand_FollowTarget`
- `SendAICommand_PickAndShootNPC`
- `SendAICommand_ShootAt`
- `SetCustomOasisIdForProximityTriggerId`
- `SetForceAiming`
- `SetGPS3DTarget`
- `SetHandsInPocketsAllowed`
- `SetIconOffsetForProximityTrigger`
- `SetItem`
- `SetItemInAWheelSlot`
- `SetNoInteractionTextForProximityTriggerId`
- `SetPriorityTarget`
- `SetSecurityCamInitialTarget`
- `SetTargetTagEntity`
- `ShowCameraClippedEntity`
- `ShowEquippedItemUIElement`
- `SquadTryToCreateTargetedSearch`
- `SquadTryToCreateTargetedSearch_v2`
- `SquadTryToCreateTargetedSearch_v3`
- `SquadTryToCreateUntargetedSearch`
- `SquadTryToCreateUntargetedSearch_v2`
- `StartFleeShooting`
- `SwitchLocalPlayerInventory`
- `SwitchLocalPlayerInventoryList`
- `SwitchLocalPlayerInventoryToEmpty`
- `SwitchLocalPlayerInventoryToNormal`
- `T _G.AbortAICmdStandAndShoot`
- `T _G.AddItem`
- `T _G.AddPhotoDetectionTarget`
- `T _G.AddPhotoDetectionTargetEntity`
- `T _G.AddPhotoDetectionTargetEntityList`
- `T _G.AddTarget`
- `T _G.AgentDrawWeapon`
- `T _G.AgentDrawWeaponShootingType`
- `T _G.AgentDrawWeaponType`
- `T _G.AgentHasItemInMainHand`
- `T _G.AllowWeaponPickup`
- `T _G.BegingHumanProjectileThrowStateMonitoring`
- `T _G.CBuddyAIManager_GetInstance`
- `T _G.ClearGPS3DTarget`
- `T _G.ClearItem`
- `T _G.CollectibleGetItemCount`
- `T _G.DisableWeaponDrop`
- `T _G.EnabledLockOnAssistanceTarget`
- `T _G.EnableScriptedHackHandler`
- `T _G.EnableWeaponDrop`
- `T _G.EndHumanProjectileThrowStateMonitoring`
- `T _G.EquipItem`
- `T _G.EquipWolfskinItemOnEntity`
- `T _G.GetDiamondPackageTargetId`
- `T _G.GetItemCount`
- `T _G.GetItemCountAtWheelPos`
- `T _G.GetItemId`
- `T _G.GetLayerNameFromProgressionLayerItem`
- `T _G.GetProjectileItemId`
- `T _G.GetTriggerComponentContacts`
- `T _G.HideCameraClippedEntity`
- `T _G.HideEquippedItemUIElement`
- `T _G.InventoryWheel_DisableDefaultActionMap`
- `T _G.InventoryWheel_EnableDefaultActionMap`
- `T _G.IsDrawingWeapon`
- `T _G.IsInventoryItemInWheel`
- `T _G.IsInventoryWeaponInLoadout`
- `T _G.IsLookAtTriggerInsideFOV`
- `T _G.IsTargetEntityTagged`
- `T _G.ModifyBulletsInClip`
- `T _G.PreventWeaponPickup`
- `T _G.RegisterAmmoCountBelowThresholdCallback`
- `T _G.RegisterMobTarget`
- `T _G.ReinforcementSetReinforcementTarget`
- `T _G.ReinforcementTriggerScriptedFlee`
- `T _G.ReloadMediaSystemService`
- `T _G.ReloadWeaponPlayer`
- `T _G.RemoveAmmoCountBelowThresholdCallback`
- `T _G.RemoveDataDriveItem`
- `T _G.RemoveItem`
- `T _G.RemovePhotoDetectionTarget`
- `T _G.RemoveTarget`
- `T _G.RequestPlayTrigger`
- `T _G.ResetScriptedHackHandler`
- `T _G.ResetWolfskinItemOnEntity`
- `T _G.SelectReadyToDrawWeapon`
- `T _G.SendAICmdSetCombatTarget`
- `T _G.SendAICmdStandAndShoot`
- `T _G.SendAICommand_Aim`
- `T _G.SendAICommand_FollowTarget`
- `T _G.SendAICommand_PickAndShootNPC`
- `T _G.SendAICommand_ShootAt`
- `T _G.SetCustomOasisIdForProximityTriggerId`
- `T _G.SetForceAiming`
- `T _G.SetGPS3DTarget`
- `T _G.SetHandsInPocketsAllowed`
- `T _G.SetIconOffsetForProximityTrigger`
- `T _G.SetItem`
- `T _G.SetItemInAWheelSlot`
- `T _G.SetNoInteractionTextForProximityTriggerId`
- `T _G.SetPriorityTarget`
- `T _G.SetSecurityCamInitialTarget`
- `T _G.SetTargetTagEntity`
- `T _G.ShowCameraClippedEntity`
- `T _G.ShowEquippedItemUIElement`
- `T _G.SquadTryToCreateTargetedSearch`
- `T _G.SquadTryToCreateTargetedSearch_v2`
- `T _G.SquadTryToCreateTargetedSearch_v3`
- `T _G.SquadTryToCreateUntargetedSearch`
- `T _G.SquadTryToCreateUntargetedSearch_v2`
- `T _G.StartFleeShooting`
- `T _G.SwitchLocalPlayerInventory`
- `T _G.SwitchLocalPlayerInventoryList`
- `T _G.SwitchLocalPlayerInventoryToEmpty`
- `T _G.SwitchLocalPlayerInventoryToNormal`
- `T _G.TriggerChatLine`
- `T _G.TriggerCLOBhvOnMonitoredCLO`
- `T _G.TriggerComponentContactsCheckNow`
- `T _G.TriggerInitialCtosDatabaseSpawn`
- `T _G.TriggerInitialSpawn`
- `T _G.TriggerIOPKickOut`
- `T _G.TriggerQuitCLOOnMonitoredCLO`
- `T _G.TriggerRespawnLocalPlayer`
- `T _G.TriggerRuleSmithRule`
- `T _G.TryTriggerHack`
- `T _G.UnspawnReleasedProjectiles`
- `TriggerChatLine`
- `TriggerCLOBhvOnMonitoredCLO`
- `TriggerComponentContactsCheckNow`
- `TriggerInitialCtosDatabaseSpawn`
- `TriggerInitialSpawn`
- `TriggerIOPKickOut`
- `TriggerQuitCLOOnMonitoredCLO`
- `TriggerRespawnLocalPlayer`
- `TriggerRuleSmithRule`
- `TryTriggerHack`
- `UnspawnReleasedProjectiles`

## Estado del juego (comprobado el 14/12/2026)

El mod pregunta esto en cada sondeo.  Todo esta medido en el juego real:

| Pregunta | Funcion | Respuesta |
|---|---|---|
| ¿Hay partida? | `GetNumberOfPlayers` | `0` en el menu, `1` en partida |
| ¿Cinematica? | `IsNarrativePlayingInTheQueue` | `1` en la cinematica de entrada y al cargar partida, `0` al recuperar el control |
| ¿Menu principal? | `GetCurrentGameModeName` | `DriverMainMenu` |
| ¿Cargando? | `IsLoadingScreenDisplayed` | `1.000000` mientras carga |
| ¿Pausa? | `GetGameTime` | el reloj se congela |

Con eso el mod pone `live=no` en el menu, al cargar, en pausa y en las
cinematicas, y solo entonces puede resistir un gatillo.

### Caida: no hay señal (medido el 14/12/2026)

Probado en partida con ocho saltos y un salto corriendo, con muestras cada
200 ms: ningun candidato cambia en el aire.

| Funcion | En el suelo y andando | Saltando |
|---|---|---|
| `IsMoveableEntityBlocked` | `0` | `0` |
| `GetMoveableEntityMovementDirection` | `0.000000` | `0.000000` |
| `GetLocationState_v2` | `-1.000000` | `-1.000000` |
| `GetAIState` | `Undefined` | `Undefined` |
| `PlayerIsDoingAction(0)` | `0` | `0` |
| `GetEntityPosition` | `nil` | `nil` |
| `GetEntityBonePosition` | `nil` | `nil` |
| `GetEntityAngle` | `nil` | `nil` |

`GetMoveableEntityMovementDirection` vale `0` tambien mientras el jugador
anda, asi que no mide el movimiento.

`GetLastHitLocation` e `IsMoveableEntityMoving` sobre la entidad del jugador
rompen el juego: la ventana deja de responder y despues el proceso se
cierra.  No usarlas.

Conclusion: la API de Lua no da ninguna señal de caida, asi que el mod no
puede quitar el efecto de L2 en el aire.  El efecto de apuntado se queda
como esta.

El sondeo de prueba (`wdlegion-probe-extra`) solo pregunta estos candidatos
en partida: si se abre un menu con el sondeo pesado activo, la ventana del
juego se colgo una vez.

## Probadas una a una: existen

| Funcion | Respuesta |
|---|---|
| `GetItemCount` | `nil` |
| `GetProjectileItemId` | `$#0` (un numero) |
| `AgentDrawWeaponType` | `nil` |
| `AgentDrawWeaponShootingType` | `nil` |

## Probadas una a una: no existen

Estas no estan en la tabla de globales, asi que no valen:

`GetAmmoCount`, `GetPlayerAmmo`, `GetWeaponAmmo`, `GetCurrentWeaponId`,
`IsWeaponInHands`, `IsAiming`, `IsPlayerAiming`, `AgentIsAiming`,
`IsAimingWeapon`, `IsWeaponAiming`, `IsAimingDownSight`, `IsPlayerAimingDownSight`,
`IsTargeting`, `IsPlayerTargeting`, `GetAimState`, `GetPlayerAimState`,
`IsForceAiming`, `IsWeaponDrawn`, `IsPlayerAimAssist`.
