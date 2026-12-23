//%attributes = {"invisible":true}
// ViewKit: cells, tables, formats, files, and errors that are collected.
var $area; $other : cs.ViewKit.Area
var $r : cs.ViewKit.Range
var $c : Collection
var $f : 4D.File
var $blob : 4D.Blob
var $w; $h : Integer
$area:=cs.ViewKit.Area.new()
$area.range("B2").value:="Item"
check($area.range(2; 2).value="Item"; "text")
$area.range("C2").value:=12.5
$area.range("C3").value:=!2024-02-29!
$area.range("C4").time(?01:02:03?)
$area.range("C5").value:=True
check($area.range("C2").value=12.5; "number")
check($area.range("C3").value=!2024-02-29!; "date")
check($area.range("C4").value=?01:02:03?; "time")
check($area.range("C5").value=True; "boolean")
check($area.range("C6").value=Null; "empty")
$area.range("E1").values:=[[1; 2]; [3; 4]; [5; 6]]
check(JSON Stringify($area.range("E1:F3").values)="[[1,2],[3,4],[5,6]]"; JSON Stringify($area.range("E1:F3").values))
$area.range("G1:G3").formula:="=E1*F1"
check(JSON Stringify($area.range("G1:G3").column)="[2,12,30]"; JSON Stringify($area.range("G1:G3").column))
check($area.range("G3").formula="=E3*F3"; $area.range("G3").formula)
PV GET CURRENT CELL($area.ref; $w; $h)
check(($w=1) & ($h=1); "the current cell stays")
check(($area.selection.length=0) || ($area.selection[0].address="A1"); "and the selection")
check(PV Get cell value type($area.ref; 3; 4)=pv value type time; "a time is a time")
check($area.ok; JSON Stringify($area.errors))
$r:=$area.range("B2:C5").bold().italic().underline(False).font("Arial"; 14).color("#FF0000").fill("#EEF4FB"; {red: 1; green: 2; blue: 3}).align("center"; "bottom").wrap().border("all"; pv border style 2; "#00FF00").width(90).height(30)
check($area.ok; JSON Stringify($area.errors))
check($r.address="B2:C5"; $r.address)
check(PV Get cell property($area.ref; 3; 5; pv style text bold)=1; "bold")
check(PV Get cell property($area.ref; 2; 2; pv style text size)=14; "size")
check(PV Get cell property($area.ref; 2; 2; pv style color back odd)=0x00EEF4FB; "back")
check(PV Get cell property($area.ref; 2; 2; pv style color back even)=0x00010203; "back even")
check(PV Get column width($area.ref; 2)=90; "width")
$area.range("E1:G3").sort("E"; "desc")
check($area.range("E1").value=5; "sorted")
$area.range("E1").name("Total")
check($area.range("Total").address="E1"; "name")
$c:=[{name: "Acme"; stock: {n: 3}}; {name: "Bolt"; stock: {n: 5}}]
$r:=$area.fill("A10"; $c; [{path: "name"; title: "Name"; width: 150}; {path: "stock.n"; title: "Stock"; format: "###0"; total: "sum"; align: "right"}])
check($area.ok; JSON Stringify($area.errors))
check($r.address="A10:B12"; $r.address)
check($area.range("B12").value=5; "table")
check($area.range("B13").value=8; "total "+$area.range("B13").formula)
$area.range("A10:B12").clear("values")
check($area.range("A11").value=Null; "cleared")
$area.range("A1:C3").select()
check(($area.selection.length=1) && ($area.selection[0].address="A1:C3"); "selection")
PICTURE PROPERTIES($area.range("B2:C5").toPicture(); $w; $h)
check($w>0; "picture")
// Files and trust
$f:=Folder(Temporary folder; fk platform path).file(Generate UUID+" 表.xlsx")
$area.save($f)
$other:=cs.ViewKit.Area.new().open($f)
check($other.ok & Not($other.trusted); JSON Stringify($other.errors))
check($other.range("B2").value="Item"; "opened")
check($other.open($f; {trust: True}).trusted; "trusted")
$blob:=$area.toBlob()
check($other.clear().fromBlob($blob).range("Total").address="E1"; "blob")
check($other.report.sheets[0].name="Sheet1"; "report "+JSON Stringify($other.report))
check(($other.report.sheets.length=1) & ($other.report.lost.length=0); "nothing lost")
$f.delete()
$other.close()
// Errors are collected and the rest applied
$w:=PV Get column width($area.ref; 9)
$area.clearErrors().range("nothing").value:=1
$area.range("nothing").width(20).bold().border("all").formula:="=1"
check($area.errors.length=2; "no such name: "+JSON Stringify($area.errors))
check(PV Get column width($area.ref; 9)=$w; "no cells, no change")
$area.clearErrors()
$area.range("H1").value:=1234.5
check($area.range("H1").text="1234.5"; "text "+$area.range("H1").text)
check($area.range("H1").format("###,##0.00").text=String(1234.5; "###,##0.00"); "text with format "+$area.range("H1").text)
$area.clearErrors()
$area.range("A1").align("middle").color("blue").bold()
check($area.errors.length=2; JSON Stringify($area.errors))
check(PV Get cell property($area.ref; 1; 1; pv style text bold)=1; "the last call worked")
$area.close()
// References
check(cs.ViewKit.Style.me.letters(703)="AAA"; "letters")
check(cs.ViewKit.Style.me.parse("$B$2:A1").right=2; "parse")
check(cs.ViewKit.Style.me.parse("B:D").bottom=0; "columns")
check(cs.ViewKit.Style.me.parse("2B")=Null; "no reference")
