//%attributes = {"invisible":true}
// Formulas call the project's methods, its variables and 4D's commands.
var viewRate : Real
var viewName : Text
var $a; $e : Integer
var $t : Text
viewRate:=0.2
viewName:="日本"
$a:=PV New offscreen area
PV SET CELL NUM VALUE($a; 1; 1; 21)
PV SET CELL FORMULA($a; 2; 1; "=view_double(A1)")
check(PV Get cell num value($a; 2; 1)=42; "method "+PV Get cell string value($a; 2; 1))
PV SET CELL FORMULA($a; 2; 2; "=A1*viewRate")
check(Abs(PV Get cell num value($a; 2; 2)-4.2)<0.0001; "variable "+PV Get cell string value($a; 2; 2))
PV SET CELL FORMULA($a; 2; 3; "=viewName")
check(PV Get cell text value($a; 2; 3)="日本"; "text variable "+PV Get cell string value($a; 2; 3))
PV SET CELL TEXT VALUE($a; 1; 4; "x")
PV SET CELL DATE VALUE($a; 1; 5; !2020-05-06!)
PV SET CELL FORMULA($a; 2; 4; "=view_describe(A4;A5;True)")
check(PV Get cell text value($a; 2; 4)="x/2020/True"; "arguments "+PV Get cell string value($a; 2; 4))
PV SET CELL FORMULA($a; 2; 5; "=Current machine")
check(PV Get cell text value($a; 2; 5)=Current machine; "4D command "+PV Get cell string value($a; 2; 5))
PV SET CELL FORMULA($a; 2; 6; "=noSuchThing(1)")
check(PV Get cell string value($a; 2; 6)="#@"; "unknown "+PV Get cell string value($a; 2; 6))
// Another value of the variable
viewRate:=0.5
PV EXECUTE COMMAND($a; pv cmd calculate now)
check(PV Get cell num value($a; 2; 2)=10.5; "calculated again "+PV Get cell string value($a; 2; 2))
// Forbidden: no call; allowed one by one
PV SET DOCUMENT PROPERTY($a; pv no external call; 1)
PV SET CELL FORMULA($a; 3; 1; "=view_double(5)")
check(PV Get cell string value($a; 3; 1)="#@"; "forbidden "+PV Get cell string value($a; 3; 1))
ARRAY TEXT($allowed; 1)
$allowed{1}:="view_double"
PV SET ALLOWED MET LIST($a; $allowed)
PV SET CELL FORMULA($a; 3; 1; "=view_double(6)")
check(PV Get cell num value($a; 3; 1)=12; "allowed "+PV Get cell string value($a; 3; 1))
ARRAY TEXT($allowed; 0)
PV GET ALLOWED MET LIST($a; $allowed)
check((Size of array($allowed)=1) && ($allowed{1}="view_double"); "allowed list")
PV DELETE OFFSCREEN AREA($a)
