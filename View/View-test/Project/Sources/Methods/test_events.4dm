//%attributes = {"invisible":true}
var viewEvents : Collection
var $a; $c; $r; $e : Integer
var $t : Text
viewEvents:=[]
$a:=PV New offscreen area
PV ON EVENT($a; pv on active cell changed; "view_on_event")
check(PV Get on event method($a; pv on active cell changed)="view_on_event"; "method name")
PV GOTO CELL($a; 3; 4)
check((viewEvents.length=1) && (viewEvents[0][2]=3) && (viewEvents[0][3]=4); JSON Stringify(viewEvents))
PV GOTO CELL($a; 3; 99)
PV GET CURRENT CELL($a; $c; $r)
check(($c=3) & ($r=4); "refused: "+String($r))
PV ON EVENT($a; pv on active cell changed; "")
viewEvents:=[]
PV ON ERROR("view_on_error")
PV GOTO CELL($a; 0; 4)
check((viewEvents.length=1) && (viewEvents[0][1]=60) && (viewEvents[0][2]#""); JSON Stringify(viewEvents))
PV GET LAST ERROR($a; $e; $t)
check(($e=60) & ($t#""); "last error "+String($e))
PV ON ERROR("")
PV DELETE OFFSCREEN AREA($a)
