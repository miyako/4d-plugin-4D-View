//%attributes = {"invisible":true}
// Every type of value goes into a cell and comes back.
var $a; $type; $red; $green; $blue; $c; $r; $w; $h : Integer
var $t : Text
var $d : Date
var $time : Time
var $p : Picture
var $x : Real
$a:=PV New offscreen area
check($a>0; "area")
PV SET CELL NUM VALUE($a; 1; 1; 12.5)
check(PV Get cell value type($a; 1; 1)=pv value type numeric; "numeric")
check((PV Get cell num value($a; 1; 1)=12.5) & (PV Get cell string value($a; 1; 1)=""); "number")
PV SET CELL STRING VALUE($a; 1; 1; "=1/4")
check(PV Get cell num value($a; 1; 1)=0.25; "a string with an equals sign is a formula")
PV SET CELL STRING VALUE($a; 1; 1; "12.5")
check((PV Get cell value type($a; 1; 1)=pv value type string) & (PV Get cell string value($a; 1; 1)="12.5"); "string")
PV SET CELL TEXT VALUE($a; 1; 2; "日本語 é 😀")
check(PV Get cell text value($a; 1; 2)="日本語 é 😀"; PV Get cell text value($a; 1; 2))
PV SET CELL DATE VALUE($a; 1; 3; !2024-02-29!)
$d:=PV Get cell date value($a; 1; 3)
check($d=!2024-02-29!; String($d))
PV SET CELL TIME VALUE($a; 1; 4; ?13:45:10?)
$time:=PV Get cell time value($a; 1; 4)
check($time=?13:45:10?; String($time))
PV SET CELL DATE TIME VALUE($a; 1; 5; !1999-12-31!; ?23:59:59?)
$d:=!00-00-00!
$time:=?00:00:00?
PV GET CELL DATE TIME VALUE($a; 1; 5; $d; $time)
check(($d=!1999-12-31!) & ($time=?23:59:59?); String($d)+" "+String($time))
PV SET CELL BOOLEAN VALUE($a; 1; 6; 1)
check(PV Get cell boolean value($a; 1; 6)=1; "boolean")
READ PICTURE FILE(test_folder.folder("tests/data").file("picture.png").platformPath; $p)
PV SET CELL PICTURE VALUE($a; 1; 7; $p)
check(PV Get cell value type($a; 1; 7)=pv value type picture; "picture type")
PICTURE PROPERTIES(PV Get cell picture value($a; 1; 7); $w; $h)
check(($w=40) & ($h=30); "picture "+String($w)+"x"+String($h))
PV SET CELL DATE VALUE($a; 1; 3; !00-00-00!)
check(PV Get cell date value($a; 1; 3)=!00-00-00!; "null date")
PV SET CELL NUM VALUE($a; 2; 1; -1234.5)
PV SET CELL PROPERTY($a; 2; 1; pv style format num; PV Add format($a; "###,##0.00;(###,##0.00)"))
check(PV Get cell num value($a; 2; 1)=-1234.5; "formatted number")
$c:=PV RGB to color(255; 128; 0)
PV COLOR TO RGB($c; $red; $green; $blue)
check(($red=255) & ($green=128) & ($blue=0); String($red))
PV SET CELL PROPERTY($a; 2; 1; pv style color text odd; $c)
check(PV Get cell property($a; 2; 1; pv style color text odd)=$c; "color")
PV SET CELL NAME($a; 2; 1; "Total"; 1)
ARRAY LONGINT($cols; 0)
ARRAY LONGINT($rows; 0)
ARRAY TEXT($names; 0)
PV GET CELL NAME LIST($a; $cols; $rows; $names)
check((Size of array($names)=1) && ($names{1}="Total") && ($cols{1}=2); "names")
// Arrays that the caller did not type yet, or typed otherwise
ARRAY REAL($realCols; 0)
PV GET CELL NAME LIST($a; $realCols; $rows; $names)
check($realCols{1}=2; "real array")
PV SET DOCUMENT INFO($a; "Title"; "Subject"; "Author"; "Company"; "Comment")
var $s; $au; $co; $cm : Text
var $cd; $md : Date
var $ct; $mt : Time
PV GET DOCUMENT INFO($a; $t; $s; $au; $co; $cm; $cd; $ct; $md; $mt)
check(($t="Title") & ($cm="Comment") & (Abs($cd-Current date)<=1); "info "+String($cd))
PV DELETE OFFSCREEN AREA($a)
PV GET CURRENT CELL($a; $c; $r)
PV GET LAST ERROR(0; $type; $t)
check($type=15; "deleted area: "+String($type))
