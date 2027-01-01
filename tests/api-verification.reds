public class NCGApiVerification {
  public func Test(p: ref<PlayerPuppet>) -> Int32 {
    if !IsDefined(p) || !p.IsAttached() || p.IsDead() {
      return 0;
    };
    let defs: ref<AllBlackboardDefinitions> = GetAllBlackboardDefs();
    let sys = GameInstance.GetBlackboardSystem(p.GetGame());
    let ui = sys.Get(defs.UI_System);
    let psm = sys.GetLocalInstanced(p.GetEntityID(), defs.PlayerStateMachine);
    let vh = sys.Get(defs.UI_ActiveVehicleData);
    let ph = sys.Get(defs.PhotoMode);
    let bd = sys.Get(defs.Braindance);
    if ui.GetBool(defs.UI_System.IsInMenu) || ph.GetBool(defs.PhotoMode.IsActive) || bd.GetBool(defs.Braindance.IsActive) || vh.GetBool(defs.UI_ActiveVehicleData.IsPlayerMounted) {
      return 0;
    };
    let actual = psm.GetInt(defs.PlayerStateMachine.UpperBody);
    let aim = EnumInt(gamePSMUpperBodyStates.Aim);
    let vehicle = psm.GetInt(defs.PlayerStateMachine.Vehicle);
    let scene = psm.GetInt(defs.PlayerStateMachine.SceneTier);
    return actual + aim + vehicle + scene;
  }
}
