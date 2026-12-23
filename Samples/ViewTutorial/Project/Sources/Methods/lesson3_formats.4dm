//%attributes = {}
#DECLARE($area : cs.ViewKit.Area) : Text
$area.clear()
var $formats : Collection
var $i : Integer
$formats:=["###,##0"; "###,##0.00"; "$###,##0.00"; "[x]0.0%"; "^^^,^^0"; "0000000"; "+###,##0;-###,##0;zero"]
$area.range("A1:C1").values:=[["Format"; "1234.5"; "-0.25"]]
$area.range("A1:C1").bold()
For ($i; 0; $formats.length-1)
	$area.range(1; $i+2).value:=$formats[$i]
	$area.range(2; $i+2; 3; $i+2).values:=[[1234.5; -0.25]]
	$area.range(2; $i+2; 3; $i+2).format($formats[$i])
End for 
$area.range("A1").width(190)
return "The display formats of 4D: they cut decimals off. Excel's, after [x], round and know percentages."
