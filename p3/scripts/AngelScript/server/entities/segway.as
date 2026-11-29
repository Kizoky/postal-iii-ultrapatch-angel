
[HIDDEN]
class CSegway : IPostal3Script
{	
	CP3SObj@ self;
	
	CSegway(CP3SObj@ obj)
	{
		@self = @obj;
	}
	
	bool IsRoamMap()
	{
		string map = gpGlobals.mapname;
		map.toLower();
		
		if ( map.findFirst("roam_") >= 0 )
		{
			return true;
		}
		
		return false;
	}
	
	// If it's a roam map, check if we can safely transition for the player
	void OnExitVehicle()
	{
		if (@self == @null)
			return;
		
		// Segways shouldn't transfer over to the next level, unless if it was forced for some reason
		// A driverless Segway in Vanilla never transferred over to the next level
		if (!self.HasAttr("ea_transition_force"))
			self.RemoveAttr("ea_transition");
	}
	
	// Vanilla Postal 3's behavior is that only roam maps can transfer over segways
	// in Angel the transition system has been modified so any P3S entity with "ea_transition" (including its children) can transfer over
	void OnEnterVehicle()
	{
		if (@self == @null)
			return;
		
		CP3SObj@ caller = self.GetCaller();
		if (@caller == @null)
		{
			// Probably a bug, so don't transfer over
			Warning("Segway has null caller in OnEnterVehicle!!\n");
			OnExitVehicle();
			return;
		}
		
		// Only roam maps
		if (IsRoamMap())
		{
			if (caller.IsPlayer())
			{
				self.SetAttr("ea_transition", 1);
				return;
			}
		}
		
		// Forced to transfer over
		if (self.HasAttr("ea_transition_force"))
		{
			self.SetAttr("ea_transition", 1);
			return;
		}
		
		if (caller.IsNPC())
		{
			// Automatically transfer over with the NPC driver
			if (caller.HasAttr("ea_transition"))
			{
				self.SetAttr("ea_transition", 1);
				return;
			}
		}
		
		// Otherwise never transfer over
		self.RemoveAttr("ea_transition");
	}
}