//%attributes = {"invisible":true}
// Clicks the middle of a cell of an area whose bars are hidden and that is not scrolled.
#DECLARE($name : Text; $area : Integer; $column : Integer; $row : Integer; $right : Boolean)
var $l; $t; $r; $b; $i : Integer
OBJECT GET COORDINATES(*; $name; $l; $t; $r; $b)
$l+=PV Get area property($area; pv row headers width)
$t+=PV Get area property($area; pv column headers height)
For ($i; 1; $column-1)
	$l+=PV Get column width($area; $i)
End for 
For ($i; 1; $row-1)
	$t+=PV Get row height($area; $i)
End for 
If ($column>0)
	$l+=PV Get column width($area; $column)\2
Else 
	$l-=10
End if 
If ($row>0)
	$t+=PV Get row height($area; $row)\2
Else 
	$t-=10
End if 
If ($right)
	POST CLICK($l; $t; Current process; *)
Else 
	POST CLICK($l; $t; Current process)
End if 
