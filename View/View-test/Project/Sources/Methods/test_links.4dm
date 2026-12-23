//%attributes = {"invisible":true}
// Cells linked with process variables of every type, and controls.
var viewText : Text
var viewReal : Real
var viewLong : Integer
var viewDate : Date
var viewTime : Time
var viewFlag : Boolean
var viewPicture : Picture
var $a; $type; $w; $h : Integer
var $v; $m; $t : Text
viewText:="Tokyo"
viewReal:=3.25
viewLong:=7
viewDate:=!2001-02-03!
viewTime:=?04:05:06?
viewFlag:=True
READ PICTURE FILE(test_folder.folder("tests/data").file("picture.png").platformPath; viewPicture)
$a:=PV New offscreen area
PV SET CELL VARIABLE($a; 1; 1; "viewText")
PV SET CELL VARIABLE($a; 1; 2; "viewReal")
PV SET CELL VARIABLE($a; 1; 3; "viewLong")
PV SET CELL VARIABLE($a; 1; 4; "viewDate")
PV SET CELL VARIABLE($a; 1; 5; "viewTime")
PV SET CELL VARIABLE($a; 1; 6; "viewFlag")
PV SET CELL VARIABLE($a; 1; 7; "viewPicture")
check(PV Get cell variable($a; 1; 3)="viewLong"; "variable name")
check(PV Get cell text value($a; 1; 1)="Tokyo"; "text "+PV Get cell string value($a; 1; 1))
check(PV Get cell num value($a; 1; 2)=3.25; "real")
check(PV Get cell num value($a; 1; 3)=7; "longint")
check(PV Get cell date value($a; 1; 4)=!2001-02-03!; "date")
check(PV Get cell time value($a; 1; 5)=?04:05:06?; "time "+String(PV Get cell time value($a; 1; 5)))
check(PV Get cell boolean value($a; 1; 6)=1; "boolean")
PICTURE PROPERTIES(PV Get cell picture value($a; 1; 7); $w; $h)
check($w=40; "picture")
// Written through the cell
PV SET CELL TEXT VALUE($a; 1; 1; "Osaka 大阪")
check(viewText="Osaka 大阪"; "text written: "+viewText)
PV SET CELL NUM VALUE($a; 1; 2; 1.5)
check(viewReal=1.5; "real written")
PV SET CELL NUM VALUE($a; 1; 3; 9)
check((viewLong=9) & (Value type(viewLong)=Is longint); "longint written")
PV SET CELL DATE VALUE($a; 1; 4; !2030-12-31!)
check(viewDate=!2030-12-31!; "date written")
PV SET CELL TIME VALUE($a; 1; 5; ?23:00:01?)
check(viewTime=?23:00:01?; "time written "+String(viewTime))
PV SET CELL BOOLEAN VALUE($a; 1; 6; 0)
check(Not(viewFlag); "boolean written")
// Changed by 4D
viewText:="Nagoya"
PV REDRAW($a)
check(PV Get cell text value($a; 1; 1)="Nagoya"; "read again: "+PV Get cell text value($a; 1; 1))
// Controls
ARRAY TEXT(viewCities; 3)
viewCities{1}:="Tokyo"
viewCities{2}:="Osaka"
viewCities{3}:="Paris"
viewCities:=2
PV SET CELL CONTROL($a; 2; 1; pv control drop down; "viewCities"; ""; "")
PV REDRAW($a)
check(PV Get cell string value($a; 2; 1)="Osaka"; "list "+PV Get cell string value($a; 2; 1))
PV GET CELL CONTROL($a; 2; 1; $type; $v; $m; $t)
check(($type=pv control drop down) & ($v="viewCities"); "control")
// Undo gives the variables back, once there is a step of the user (Fill stands for it here)
PV SET CELL NUM VALUE($a; 5; 1; 1)
PV SELECT RANGE($a; 5; 1; 5; 2; pv selection set)
PV EXECUTE COMMAND($a; pv cmd edit fill down)
PV SET CELL TEXT VALUE($a; 1; 1; "Kobe")
PV SET CELL NUM VALUE($a; 1; 2; 77)
PV SET CELL DATE VALUE($a; 1; 4; !2001-01-01!)
PV EXECUTE COMMAND($a; pv cmd edit undo)
check((viewText="Nagoya") & (viewReal=1.5) & (viewDate=!2030-12-31!); "undone: "+viewText+" "+String(viewReal)+" "+String(viewDate))
check(PV Get cell text value($a; 1; 1)="Nagoya"; "undone in the cell")
PV EXECUTE COMMAND($a; pv cmd edit redo)
check((viewText="Kobe") & (viewReal=77); "redone: "+viewText)
viewReal:=78
PV EXECUTE COMMAND($a; pv cmd edit undo)
PV GET LAST ERROR($a; $type; $t)
check(($type=1015) & (viewReal=78) & (viewText="Kobe"); "changed elsewhere: "+String($type))
PV DELETE OFFSCREEN AREA($a)
