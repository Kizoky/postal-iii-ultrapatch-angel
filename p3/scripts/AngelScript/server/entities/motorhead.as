
// God mode remover/checker for Motorhead
[HIDDEN]
class CMotorheadGodMode : IPostal3Script
{	
	// Remove god mode from Motorhead when on MLG/MLI
	[HOOK NPC OnFSMStart GLOBAL]
	void OnFSMStart()
	{
		CP3SObj@ self = GetContextCaller();
		if (@self == @null)
			return;
			
		// Only Motorhead
		if (!self.IsMotorhead())
			return;
			
		string map = gpGlobals.mapname;
		map.toLower();
		
		// Motorhead can now transfer with the Player, so make him invulnerable always
		if (map != "mlg" && map != "mli")
		{
			self.SetAttr("ea_invulnerable", 1);
		}
		else
		{
			self.RemoveAttr("ea_invulnerable");
		}
		
		// Fall back to Motorhead's own OnFSMStart func....
		server.InstantExecution("CMotorhead", "OnFSMStart", self);
	}
}

[HIDDEN]
class CMotorhead : IPostal3Script
{
	CP3SObj@ self;
	CMotorhead(CP3SObj@ obj)
	{
		@self = @obj;
	}
	
	void OnFSMStart()
	{
		// ...
	}
	
	void OnOutOfWorldTransition()
	{
		if (@self == @null)
			return;
			
		CP3SObj@ player = self.GetMyOwner();
		if (@player == @null)
		{
			//Warning("Motorhead without owner flying outside the map, brace for crashing...\n");
			return;
		}
		
		//Warning("Motorhead outside the world (suppressed by save/restore) teleported to player\n");
		Teleport(self.GetBaseEntity(), player.GetBaseEntity().GetAbsOrigin());
	}
}