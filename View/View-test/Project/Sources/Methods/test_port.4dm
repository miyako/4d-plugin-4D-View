//%attributes = {"invisible":true}
// The two methods of the migration guide: a sheet with every kind of value comes back the same.
var $a; $b; $c; $r; $k; $e : Integer
var $file : 4D.File
var $t : Text
var $h1; $h2 : Time
var $d1; $d2 : Date
$file:=Folder(Temporary folder; fk platform path).file("view "+Generate UUID+".txt")
$a:=PV New offscreen area
PV SET CELL TEXT VALUE($a; 1; 1; "Budget 予算")
PV SET CELL TEXT VALUE($a; 1; 2; "two"+Char(Carriage return)+"lines")
PV SET CELL TEXT VALUE($a; 1; 3; "=not a formula")
PV SET CELL NUM VALUE($a; 2; 1; 1234.5678)
PV SET CELL NUM VALUE($a; 2; 2; -0.25)
PV SET CELL DATE VALUE($a; 2; 3; !2026-03-15!)
PV SET CELL TIME VALUE($a; 3; 1; ?13:45:10?)
PV SET CELL DATE TIME VALUE($a; 3; 2; !2026-12-31!; ?23:59:59?)
PV SET CELL BOOLEAN VALUE($a; 3; 3; 1)
PV SET CELL NAME($a; 2; 1; "tax"; 1)
PV SET CELL FORMULA($a; 1; 4; "=Sum(B1:B2)+tax*$B$1")
PV SET CELL FORMULA($a; 2; 4; "=If(A4>10;\"over; \"+A1;\"under\")")
PV SET RANGE PROPERTY($a; 1; 1; 2; 2; pv style text bold; 1)
PV SET RANGE PROPERTY($a; 1; 1; 3; 1; pv style color back odd; 0x001F6FB4)
PV SET RANGE PROPERTY($a; 1; 1; 3; 1; pv style color text odd; 0x00FFFFFF)
PV SET CELL PROPERTY($a; 2; 1; pv style format num; PV Add format($a; "###,##0.000"))
PV SET CELL PROPERTY($a; 1; 2; pv style text font; PV Add font($a; "Courier New"))
PV SET CELL PROPERTY($a; 1; 2; pv style automatic word wrap; 1)
PV SET CELL PROPERTY($a; 3; 3; pv style hor alignment; pv value hor alignment center)
PV SET CELL PROPERTY($a; 3; 4; pv style color back even; 0x00FFF3D6)
PV SET COLUMNS WIDTH($a; 2; 2; 150)
PV SET ROWS HEIGHT($a; 2; 2; 44)
view_export($a; $file.platformPath; 3; 4)
$b:=PV New offscreen area
view_import($b; $file; "UTF-8")
For ($r; 1; 4)
	For ($c; 1; 3)
		$t:=String($c)+","+String($r)+" "
		check(PV Get cell value type($a; $c; $r)=PV Get cell value type($b; $c; $r); $t+"type")
		check(PV Get cell text value($a; $c; $r)=PV Get cell text value($b; $c; $r); $t+PV Get cell text value($b; $c; $r))
		check(PV Get cell num value($a; $c; $r)=PV Get cell num value($b; $c; $r); $t+"number")
		check(PV Get cell formula($a; $c; $r)=PV Get cell formula($b; $c; $r); $t+PV Get cell formula($b; $c; $r))
		check(PV Get cell name($a; $c; $r)=PV Get cell name($b; $c; $r); $t+"name")
		PV GET CELL DATE TIME VALUE($a; $c; $r; $d1; $h1)
		PV GET CELL DATE TIME VALUE($b; $c; $r; $d2; $h2)
		check(($d1=$d2) & ($h1=$h2); $t+"date "+String($d2)+" "+String($h2))
		For ($k; pv style format bool; pv style automatic word wrap)
			If (($k#5) & ($k#pv style format picture))
				check(PV Get cell property($a; $c; $r; $k)=PV Get cell property($b; $c; $r; $k); $t+"property "+String($k))
			End if 
		End for 
	End for 
End for 
check((PV Get column width($b; 2)=150) & (PV Get row height($b; 2)=44); "sizes")
PV GET LAST ERROR($b; $e; $t)
check($e=0; "last error "+String($e)+" "+$t)
PV DELETE OFFSCREEN AREA($a)
PV DELETE OFFSCREEN AREA($b)
$file.delete()
