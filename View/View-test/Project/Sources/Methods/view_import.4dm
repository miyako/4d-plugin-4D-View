//%attributes = {"invisible":true}
// Rebuilds a sheet from the file of view_export. $encoding: "macintosh" or "windows-1252"
// for a file written by 4D 2004, "UTF-8" for one written by a later version.
#DECLARE($area : Integer; $file : 4D.File; $encoding : Text)
var $line; $t : Text
var $f; $d; $p; $formulas : Collection
var $fonts; $formats : Object
var $c; $r; $k; $v : Integer
var $day : Date
$p:=[pv style format num; pv style text font; pv style format date time; pv style color back even; pv style color back odd; pv style color text even; pv style color text odd; pv style color minus even; pv style color minus odd; pv style text size; pv style text bold; pv style text italic; pv style text underline; pv style hor alignment; pv style vert alignment; pv style rotation; pv style automatic word wrap; pv style locked; pv style hidden]
$fonts:={}
$formats:={}
$formulas:=[]
For each ($line; Split string($file.getText($encoding; Document with CR); Char(Carriage return); sk ignore empty strings))
	$f:=Split string($line; Char(Tab))
	$c:=Num($f[1])
	Case of
		: ($f[0]="font")
			$fonts["n"+$f[1]]:=$f[2]
		: ($f[0]="format")
			$formats["n"+$f[1]]:=$f[2]
		: ($f[0]="width")
			PV SET COLUMNS WIDTH($area; $c; $c; Num($f[2]))
		: ($f[0]="height")
			PV SET ROWS HEIGHT($area; $c; $c; Num($f[2]))
		: ($f[0]="cell")
			$r:=Num($f[2])
			$t:=Replace string($f[4]; "¶"; Char(Carriage return))
			Case of
				: ($f[5]#"")  // when all cells and names are there
					$formulas.push({column: $c; row: $r; formula: Replace string($f[5]; "¶"; Char(Carriage return))})
				: (Num($f[3])=pv value type numeric)
					PV SET CELL NUM VALUE($area; $c; $r; Num(Replace string($t; ","; "."); "."))
				: (Num($f[3])=pv value type string)
					PV SET CELL TEXT VALUE($area; $c; $r; $t)
				: (Num($f[3])=pv value type boolean)
					PV SET CELL BOOLEAN VALUE($area; $c; $r; Num($t))
				: (Num($f[3])=pv value type date) | (Num($f[3])=pv value type time) | (Num($f[3])=pv value type date time)
					$d:=Split string($t; "-")
					$day:=Add to date(!00-00-00!; Num($d[0]); Num($d[1]); Num($d[2]))
					Case of
						: (Num($f[3])=pv value type time)
							PV SET CELL TIME VALUE($area; $c; $r; Time(Num($d[3])))
						: (Num($f[3])=pv value type date)
							PV SET CELL DATE VALUE($area; $c; $r; $day)
						Else 
							PV SET CELL DATE TIME VALUE($area; $c; $r; $day; Time(Num($d[3])))
					End case 
			End case 
			If ($f[6]#"")
				PV SET CELL NAME($area; $c; $r; $f[6]; 1)
			End if 
			For ($k; 0; $p.length-1)
				$v:=Num($f[7+$k])
				Case of
					: ($k=0)
						$v:=($formats["n"+$f[7]]=Null) ? 0 : PV Add format($area; $formats["n"+$f[7]])
					: ($k=1)
						$v:=PV Add font($area; String($fonts["n"+$f[8]]))
				End case 
				If ($v#PV Get cell property($area; $c; $r; $p[$k]))
					PV SET CELL PROPERTY($area; $c; $r; $p[$k]; $v)
				End if 
			End for 
	End case 
End for each 
var $formula : Object
For each ($formula; $formulas)
	PV SET CELL FORMULA($area; $formula.column; $formula.row; $formula.formula)
End for each 
