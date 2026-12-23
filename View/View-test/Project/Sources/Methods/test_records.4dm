//%attributes = {"invisible":true}
// Fields in cells, in lists and in dynamic columns, with a relation; reports.
var $a; $i; $e : Integer
var $t : Text
var $p : Picture
READ PICTURE FILE(test_folder.folder("tests/data").file("picture.png").platformPath; $p)
For ($i; 1; 3)
	CREATE RECORD([Companies])
	[Companies]name:=["Acme"; "Bolt"; "Core"][$i-1]
	[Companies]city:=["Tokyo"; "Osaka"; "Paris"][$i-1]
	SAVE RECORD([Companies])
End for 
For ($i; 1; 250)
	CREATE RECORD([People])
	[People]firstname:="First"+String($i; "000")
	[People]name:="Name"+String(251-$i; "000")
	[People]salary:=1000+($i*1.5)
	[People]born:=!1980-01-01!+$i
	[People]starts:=?08:00:00?+$i
	[People]active:=($i%2=0)
	[People]level:=$i%5
	If ($i=1)
		[People]photo:=$p
	End if 
	QUERY([Companies]; [Companies]name=["Acme"; "Bolt"; "Core"][$i%3])
	[People]company_id:=[Companies]ID
	SAVE RECORD([People])
End for 
ALL RECORDS([People])
ORDER BY([People]; [People]ID; >)
$a:=PV New offscreen area

// One field of the current record
FIRST RECORD([People])
For ($i; 2; 9)
	PV SET CELL FIELD($a; 1; $i; Table(->[People]); $i)
End for 
check(PV Get cell text value($a; 1; 2)="First001"; "text field "+PV Get cell string value($a; 1; 2))
check(PV Get cell num value($a; 1; 4)=1001.5; "real field")
check(PV Get cell date value($a; 1; 5)=!1980-01-02!; "date field")
check(PV Get cell time value($a; 1; 6)=?08:00:01?; "time field "+String(PV Get cell time value($a; 1; 6)))
check(PV Get cell boolean value($a; 1; 7)=0; "boolean field")
check(PV Get cell num value($a; 1; 8)=1; "integer field")
check(PV Get cell value type($a; 1; 9)=pv value type picture; "picture field")
PV SET CELL TEXT VALUE($a; 1; 2; "Hanako 花子")
check([People]firstname="Hanako 花子"; "written into the record")
NEXT RECORD([People])
PV REDRAW($a)
check(PV Get cell text value($a; 1; 2)="First002"; "next record "+PV Get cell string value($a; 1; 2))
PV SET CELL FORMULA($a; 2; 1; "=[People]name")
check(PV Get cell text value($a; 2; 1)="Name249"; "field in a formula: "+PV Get cell string value($a; 2; 1))

// Fields of the selection, a related one too
PV EXECUTE COMMAND($a; pv cmd file new)
FIRST RECORD([People])
PV FIELD TO CELLS($a; pv to the bottom; 1; 1; 1; 2; 2; 3)
PV FIELD TO CELLS($a; pv to the bottom; 2; 1; 1; 2; 1; 2)
PV GET LAST ERROR($a; $e; $t)
check($e=0; "field to cells")
check(PV Get cell text value($a; 1; 250)="Name001"; "last of the selection "+PV Get cell string value($a; 1; 250))
check(PV Get cell text value($a; 2; 1)="Bolt"; "related field "+PV Get cell string value($a; 2; 1))
check(Selected record number([People])=1; "the selection stays where it was")

// Dynamic columns
PV EXECUTE COMMAND($a; pv cmd file new)
ARRAY LONGINT($tables; 4)
ARRAY LONGINT($fields; 4)
ARRAY TEXT($methods; 4)
$tables{1}:=2
$fields{1}:=3
$tables{2}:=2
$fields{2}:=4
$tables{3}:=1
$fields{3}:=2
$tables{4}:=0
$fields{4}:=Is text
$methods{4}:="view_column"
PV ADD DYNAMIC FIELDS($a; 2; $tables; $fields; $methods)
PV GET LAST ERROR($a; $e; $t)
check($e=0; "dynamic fields")
check(PV Get cell text value($a; 1; 201)="Name050"; "row 201 "+PV Get cell string value($a; 1; 201))
check(PV Get cell text value($a; 3; 201)="Acme"; "related "+PV Get cell string value($a; 3; 201))
check(PV Get cell text value($a; 4; 201)="Row 201"; "calculated "+PV Get cell string value($a; 4; 201))
PV SET CELL NUM VALUE($a; 2; 201; 5)
QUERY SELECTION([People]; [People]name="Name050")
check([People]salary=5; "saved in the record "+String([People]salary))
ALL RECORDS([People])
PV SET AREA PROPERTY($a; pv headers sort; pv sort allowed)
PV SORT COLUMN($a; 1; pv ascending sort)
FIRST RECORD([People])
check([People]name="Name001"; "the selection is sorted: "+[People]name)
check(PV Get cell text value($a; 1; 1)="Name001"; "and the sheet: "+PV Get cell string value($a; 1; 1))
REDUCE SELECTION([People]; 10)
PV UPDATE DYNAMIC AREA($a)
check(PV Get cell value type($a; 1; 11)=pv value type none; "ten rows")

// A report: average salary for each company
PV EXECUTE COMMAND($a; pv cmd file new)
ALL RECORDS([People])
ORDER BY([People]; [People]company_id; >)
PV REPORT ONE($a; 1; 1; 2; 1; 2; pv report function average; 2; 4; 0; 1; "Average")
PV GET LAST ERROR($a; $e; $t)
check($e=0; "report")

PV DELETE OFFSCREEN AREA($a)
