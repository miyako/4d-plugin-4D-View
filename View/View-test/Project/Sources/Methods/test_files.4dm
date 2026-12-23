//%attributes = {"invisible":true}
var $a; $b; $e; $w; $h : Integer
var $f : 4D.Folder
var $t; $path : Text
var $blob; $print : Blob
var $p : Picture
$f:=Folder(Temporary folder; fk platform path).folder("4D View 試験 "+Generate UUID)
$f.create()
$a:=PV New offscreen area
PV SET CELL TEXT VALUE($a; 1; 1; "Item 品")
PV SET CELL NUM VALUE($a; 2; 1; 3)
PV SET CELL FORMULA($a; 3; 1; "=B1*2")
PV SET CELL PROPERTY($a; 1; 1; pv style text bold; 1)
$path:=$f.platformPath+"book.xlsx"
PV SAVE DOCUMENT($a; $path; 0; 1; pv view)
check((OK=1) & (Document=$path) & ($f.file("book.xlsx").exists); "saved "+Document)
$b:=PV New offscreen area
PV OPEN DOCUMENT($b; $path; 0)
check((OK=1) & (PV Get cell text value($b; 1; 1)="Item 品") & (PV Get cell num value($b; 3; 1)=6); "opened")
check(PV Get cell property($b; 1; 1; pv style text bold)=1; "bold")
check(PV Get cell formula($b; 3; 1)="=B1*2"; PV Get cell formula($b; 3; 1))
check(PV Get document property($b; pv no external call)=1; "a file is not trusted")
PV SAVE DOCUMENT($a; $path; 0; 0; pv view)
PV GET LAST ERROR($a; $e; $t)
check(($e=26) & (OK=0); "exists already: "+String($e))
$blob:=PV Area to blob($a)
PV BLOB TO AREA($b; $blob)
check((PV Get cell num value($b; 3; 1)=6) & (PV Get document property($b; pv no external call)=0); "blob")
$blob:=PV Copy to blob($a)
PV PASTE FROM BLOB($b; $blob; 1; 1; 1; 1)
$print:=PV Print settings to blob($a)
PV BLOB TO PRINT SETTINGS($b; $print)
PV GET LAST ERROR($b; $e; $t)
check($e=0; "print settings")
var $o : Object
For each ($o; [{e: "txt"; f: pv tab tab return}; {e: "slk"; f: pv sylk}; {e: "html"; f: pv html}; {e: "xlsx"; f: pv xlsx}; {e: "csv"; f: pv csv}; {e: "pdf"; f: pv pdf}; {e: "png"; f: pv png}; {e: "jpg"; f: pv jpeg}; {e: "svg"; f: pv svg}])
	PV EXPORT($a; $f.platformPath+"export."+$o.e; 1; $o.f)
	check((OK=1) & ($f.file("export."+$o.e).size>5); "export "+$o.e)
End for each 
PV OPEN DOCUMENT($b; $f.platformPath+"export.csv"; 0)
check(PV Get cell num value($b; 3; 1)=6; "CSV read")
$p:=PV Create picture($a; 1; 1; 3; 2; 0)
PICTURE PROPERTIES($p; $w; $h)
check(($w>300) & ($h>30); "picture "+String($w)+"x"+String($h))
WRITE PICTURE FILE($f.platformPath+"create.png"; $p; ".png")
// To a PDF through the print settings of the document
PV SET PRINT PROPERTY($a; pv print destination; pv destination PDF file; $f.platformPath+"print.pdf")
PV PRINT($a)
PV GET LAST ERROR($a; $e; $t)
check(($e=0) & ($f.file("print.pdf").exists); "print to PDF")
PV PRINT FORMULAS($a)
check(OK=1; "formulas")
$f.delete(Delete with contents)
PV DELETE OFFSCREEN AREA($a)
PV DELETE OFFSCREEN AREA($b)
// A workbook of another application: the formula stays, and code learns what was lost
var $r : Object
$a:=PV New offscreen area
PV OPEN DOCUMENT($a; test_folder.folder("tests/data").file("other-application.xlsx").platformPath; 0)
check(PV Get cell formula($a; 2; 4)="=SUM(B2:B3)*Rate"; PV Get cell formula($a; 2; 4))
check(PV Get cell num value($a; 2; 4)=24; "last value")
$r:=PV Get document report($a)
check(($r.sheets.length=2) & ($r.sheets[0].name="Sales"); JSON Stringify($r))
check($r.lost.query("kind = :1"; "charts").length=1; JSON Stringify($r.lost))
PV DELETE OFFSCREEN AREA($a)
$r:=PV Get document report($a)
check($r=Null; "no area, no report")
