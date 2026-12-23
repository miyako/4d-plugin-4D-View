//%attributes = {}
// The events of lesson 8. True refuses what the user did.
#DECLARE($area : Integer; $event : Integer; $modifiers : Integer; $column : Integer; $row : Integer; $key : Integer) : Boolean
var $quantity : Real
If (($event=pv on cell value changed) & ($column=2) & ($row>1))
	$quantity:=PV Get cell num value($area; $column; $row)
	If (($quantity<1) | ($quantity>100))
		PV SET CELL TEXT VALUE($area; 1; 6; "B"+String($row)+" must be from 1 to 100")
		return True
	End if 
	PV SET CELL TEXT VALUE($area; 1; 6; "")
End if 
return False
