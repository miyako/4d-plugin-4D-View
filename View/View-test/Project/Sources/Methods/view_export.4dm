//%attributes = {"invisible":true}
#DECLARE($area : Integer; $path : Text; $columns : Integer; $rows : Integer)  // manual:hide
// The manual shows the lines after "2004:" instead, which 4D 21 does not compile.  // manual:hide
// view_export (area; path; last column; last row)   For the old 4D: uses only what 4D 2004 has.
// 2004: C_LONGINT($1; $3; $4; $area; $columns; $rows)
// 2004: C_TEXT($2; $path)
// 2004: $area:=$1
// 2004: $path:=$2
// 2004: $columns:=$3
// 2004: $rows:=$4
C_LONGINT($c; $r; $i; $k; $type; $v)
C_TEXT($line; $t; $tab)
C_DATE($d)
C_TIME($h; $file)
ARRAY LONGINT($fonts; 0)
ARRAY TEXT($fontNames; 0)
ARRAY LONGINT($formats; 0)
ARRAY TEXT($formatTexts; 0)
ARRAY LONGINT($p; 19)  // the properties, in the order view_import expects
$p{1}:=pv style format num
$p{2}:=pv style text font
$p{3}:=pv style format date time
$p{4}:=pv style color back even
$p{5}:=pv style color back odd
$p{6}:=pv style color text even
$p{7}:=pv style color text odd
$p{8}:=pv style color minus even
$p{9}:=pv style color minus odd
$p{10}:=pv style text size
$p{11}:=pv style text bold
$p{12}:=pv style text italic
$p{13}:=pv style text underline
$p{14}:=pv style hor alignment
$p{15}:=pv style vert alignment
$p{16}:=pv style rotation
$p{17}:=pv style automatic word wrap
$p{18}:=pv style locked
$p{19}:=pv style hidden
$tab:=Char(9)
$file:=Create document($path)
PV GET FONT LIST($area; $fonts; $fontNames)
PV GET FORMAT LIST($area; $formats; $formatTexts)
For ($i; 1; Size of array($fonts))
	SEND PACKET($file; "font"+$tab+String($fonts{$i})+$tab+$fontNames{$i}+Char(13))
End for
For ($i; 1; Size of array($formats))
	SEND PACKET($file; "format"+$tab+String($formats{$i})+$tab+$formatTexts{$i}+Char(13))
End for
For ($c; 1; $columns)
	SEND PACKET($file; "width"+$tab+String($c)+$tab+String(PV Get column width($area; $c))+Char(13))
End for
For ($r; 1; $rows)
	SEND PACKET($file; "height"+$tab+String($r)+$tab+String(PV Get row height($area; $r))+Char(13))
	For ($c; 1; $columns)
		$type:=PV Get cell value type($area; $c; $r)
		$t:=""
		Case of
			: ($type=pv value type numeric)
				$t:=String(PV Get cell num value($area; $c; $r))
			: ($type=pv value type string)
				$t:=PV Get cell text value($area; $c; $r)
			: ($type=pv value type boolean)
				$t:=String(PV Get cell boolean value($area; $c; $r))
			: (($type=pv value type date) | ($type=pv value type time) | ($type=pv value type date time))
				$d:=!00/00/00!
				$h:=?00:00:00?
				If ($type=pv value type time)
					$h:=PV Get cell time value($area; $c; $r)
				Else
					PV GET CELL DATE TIME VALUE($area; $c; $r; $d; $h)
				End if
				$v:=$h+0
				$t:=String(Year of($d))+"-"+String(Month of($d))+"-"+String(Day of($d))+"-"+String($v)
		End case
		$line:="cell"+$tab+String($c)+$tab+String($r)+$tab+String($type)
		For ($k; 1; 3)  // the value, the formula, the name
			If ($k=2)
				$t:=PV Get cell formula($area; $c; $r)
			End if
			If ($k=3)
				$t:=PV Get cell name($area; $c; $r)
			End if
			$t:=Replace string($t; $tab; " ")
			$t:=Replace string($t; Char(13); "¶")
			$line:=$line+$tab+$t
		End for
		For ($k; 1; Size of array($p))
			$line:=$line+$tab+String(PV Get cell property($area; $c; $r; $p{$k}))
		End for
		SEND PACKET($file; $line+Char(13))
	End for
End for
CLOSE DOCUMENT($file)
