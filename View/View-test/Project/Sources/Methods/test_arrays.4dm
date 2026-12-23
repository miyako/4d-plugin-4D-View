//%attributes = {"invisible":true}
// Arrays copied to cells and back, dynamic columns and their sorting.
var $a; $i; $e : Integer
var $t : Text
$a:=PV New offscreen area
ARRAY TEXT($texts; 3)
ARRAY REAL($reals; 3)
ARRAY LONGINT($longs; 3)
ARRAY DATE($dates; 3)
ARRAY TIME($times; 3)
ARRAY BOOLEAN($flags; 3)
For ($i; 1; 3)
	$texts{$i}:="T"+String($i)
	$reals{$i}:=$i+0.5
	$longs{$i}:=$i*10
	$dates{$i}:=!2024-01-01!+$i
	$times{$i}:=?01:00:00?*$i
	$flags{$i}:=($i=2)
End for 
PV ARRAY TO CELLS($a; pv to the bottom; 1; 1; 1; $texts)
PV ARRAY TO CELLS($a; pv to the bottom; 2; 1; 1; $reals)
PV ARRAY TO CELLS($a; pv to the bottom; 3; 1; 1; $longs)
PV ARRAY TO CELLS($a; pv to the bottom; 4; 1; 1; $dates)
PV ARRAY TO CELLS($a; pv to the bottom; 5; 1; 1; $times)
PV ARRAY TO CELLS($a; pv to the bottom; 6; 1; 1; $flags)
check(PV Get cell text value($a; 1; 3)="T3"; "text array")
check(PV Get cell num value($a; 2; 2)=2.5; "real array")
check(PV Get cell num value($a; 3; 3)=30; "longint array")
check(PV Get cell date value($a; 4; 1)=!2024-01-02!; "date array")
check(PV Get cell time value($a; 5; 2)=?02:00:00?; "time array "+String(PV Get cell time value($a; 5; 2)))
check(PV Get cell boolean value($a; 6; 2)=1; "boolean array")
ARRAY TEXT($texts; 0)
ARRAY DATE($dates; 0)
ARRAY TIME($times; 0)
ARRAY REAL($reals; 0)
ARRAY BOOLEAN($flags; 0)
PV CELLS TO ARRAY($a; pv to the bottom; 1; 1; $texts; 3)
PV CELLS TO ARRAY($a; pv to the bottom; 2; 1; $reals; 3)
PV CELLS TO ARRAY($a; pv to the bottom; 4; 1; $dates; 3)
PV CELLS TO ARRAY($a; pv to the bottom; 5; 1; $times; 3)
PV CELLS TO ARRAY($a; pv to the bottom; 6; 1; $flags; 3)
check((Size of array($texts)=3) && ($texts{3}="T3"); "texts back")
check((Size of array($reals)=3) && ($reals{2}=2.5); "reals back")
check((Size of array($dates)=3) && ($dates{1}=!2024-01-02!); "dates back")
check((Size of array($times)=3) && (Time($times{3})=?03:00:00?); "times back "+String($times{3}))
check((Size of array($flags)=3) && $flags{2} && Not($flags{1}); "booleans back")

// Dynamic columns: 4D's arrays, read when they are needed
ARRAY TEXT(viewNames; 1000)
ARRAY REAL(viewAmounts; 1000)
ARRAY LONGINT(viewTwo; 2; 1000)
For ($i; 1; 1000)
	viewNames{$i}:="Name "+String($i; "0000")
	viewAmounts{$i}:=1000-$i
	viewTwo{2}{$i}:=$i*2
End for 
PV EXECUTE COMMAND($a; pv cmd file new)
ARRAY TEXT($columns; 3)
$columns{1}:="viewNames"
$columns{2}:="viewAmounts"
$columns{3}:="viewTwo{2}"
PV ADD DYNAMIC ARRAYS($a; $columns)
PV GET LAST ERROR($a; $e; $t)
check($e=0; "dynamic arrays")
check(PV Get cell text value($a; 1; 1000)="Name 1000"; "last row: "+PV Get cell string value($a; 1; 1000))
check(PV Get cell num value($a; 3; 500)=1000; "two dimensions: "+PV Get cell string value($a; 3; 500))
PV SET CELL NUM VALUE($a; 2; 10; -5)
check(viewAmounts{10}=-5; "written into the array")
PV SET AREA PROPERTY($a; pv headers sort; pv sort allowed)
PV SORT COLUMN($a; 2; pv ascending sort)
check((viewAmounts{1}=-5) & (viewNames{1}="Name 0010") & (viewTwo{2}{1}=20); "sorted together: "+viewNames{1})
check(PV Get cell text value($a; 1; 1)="Name 0010"; "sorted on the sheet: "+PV Get cell string value($a; 1; 1))
viewNames{1}:="Changed"
PV UPDATE DYNAMIC AREA($a)
check(PV Get cell text value($a; 1; 1)="Changed"; "updated")
PV DELETE OFFSCREEN AREA($a)
