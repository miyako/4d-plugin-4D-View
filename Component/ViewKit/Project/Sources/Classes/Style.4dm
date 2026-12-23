// Colors and cell references, for the other classes and for your own code: cs.ViewKit.Style.me
shared singleton Class constructor
	
	// A color for the PV commands (0x00RRGGBB) from "#1F6FB4", "1F6FB4", a number, {red; green; blue}
	// (0 to 255) or {index} (4D View's palette). -1 when it is none of these.
Function color($color : Variant) : Integer
	var $s : Text
	var $i; $n; $digit : Integer
	Case of 
		: ((Value type($color)=Is real) || (Value type($color)=Is longint))
			return $color
		: ((Value type($color)=Is object) && ($color.index#Null))
			return PV Index to color($color.index)
		: ((Value type($color)=Is object) && ($color.red#Null))
			return (Num($color.red)*65536)+(Num($color.green)*256)+Num($color.blue)
		: (Value type($color)=Is text)
			$s:=Lowercase(Replace string($color; "#"; ""))
			If (Length($s)=6)
				For ($i; 1; 6)
					$digit:=Position($s[[$i]]; "0123456789abcdef")
					If ($digit=0)
						return -1
					End if 
					$n:=($n*16)+$digit-1
				End for 
				return $n
			End if 
	End case 
	return -1
	
	// "AB" for 28.
Function letters($column : Integer) : Text
	var $s : Text
	While ($column>0)
		$s:=Char(65+(($column-1)%26))+$s
		$column:=($column-1)\26
	End while 
	return $s
	
	// {left; top; right; bottom} from "B2", "$A$1:C10", "B:D" (columns) or "2:4" (rows). Null when it is no reference.
Function parse($reference : Text) : Object
	var $parts : Collection
	var $o; $p : Object
	var $part; $c : Text
	var $i; $column; $row; $code : Integer
	$parts:=[]
	For each ($part; Split string(Uppercase(Replace string($reference; "$"; "")); ":"; sk trim spaces))
		$column:=0
		$row:=0
		For ($i; 1; Length($part))
			$code:=Character code($part[[$i]])
			Case of 
				: (($code>=65) & ($code<=90) & ($row=0))
					$column:=($column*26)+$code-64
				: (($code>=48) & ($code<=57))
					$row:=($row*10)+$code-48
				Else 
					return Null
			End case 
		End for 
		If ($column=0) & ($row=0)
			return Null
		End if 
		$parts.push({c: $column; r: $row})
	End for each 
	If ($parts.length=0) | ($parts.length>2)
		return Null
	End if 
	$o:=$parts[0]
	$p:=$parts[$parts.length-1]
	If (($o.c=0)#($p.c=0)) | (($o.r=0)#($p.r=0)) | (($parts.length=1) & (($o.c=0) | ($o.r=0)))
		return Null
	End if 
	return {left: $o.c=0 ? 1 : (($o.c<$p.c) ? $o.c : $p.c); right: ($o.c<$p.c) ? $p.c : $o.c; top: $o.r=0 ? 1 : (($o.r<$p.r) ? $o.r : $p.r); bottom: ($o.r<$p.r) ? $p.r : $o.r}
