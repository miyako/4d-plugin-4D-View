// Some cells of a spreadsheet, from cs.ViewKit.Area.range(). Functions that change cells return the range,
// so that calls can follow each other.
//   $area.range("A1:D1").bold().fill("#1F6FB4").color("#FFFFFF").align("center")
property area : cs.Area
property left; top; right; bottom : Integer

Class constructor($area : cs.Area; $left : Integer; $top : Integer; $right : Integer; $bottom : Integer)
	This.area:=$area
	This.left:=$left
	This.top:=$top
	This.right:=$right
	This.bottom:=$bottom
	
	// "B2:C10"
Function get address() : Text
	var $s : cs.Style
	$s:=cs.Style.me
	If (This._none())
		return ""
	End if 
	return $s.letters(This.left)+String(This.top)+(((This.left=This.right) & (This.top=This.bottom)) ? "" : ":"+$s.letters(This.right)+String(This.bottom))
	
	// MARK: - Values
	
	// The first cell's value: a text, number, date, time, boolean, picture or Null. A text is written as text,
	// never as a formula.
Function get value() : Variant
	If (This._none())
		return Null
	End if 
	return This._get(This.left; This.top)
	
	// The same value for every cell. 4D hands a time over as its number of seconds: use time() for that.
Function set value($value : Variant)
	var $x; $y : Integer
	For ($y; This.top; This.bottom)
		For ($x; This.left; This.right)
			This._set($x; $y; $value)
		End for 
	End for 
	
	// The same time for every cell.
Function time($time : Time) : cs.Range
	var $x; $y : Integer
	If (This._none())
		return This
	End if 
	For ($y; This.top; This.bottom)
		For ($x; This.left; This.right)
			PV SET CELL TIME VALUE(This.area.ref; $x; $y; $time)
		End for 
	End for 
	This.area._check("PV SET CELL TIME VALUE")
	return This
	
	// The rows, each a collection of values.
Function get values() : Collection
	var $rows; $row : Collection
	var $x; $y : Integer
	$rows:=[]
	If (This._none())
		return $rows
	End if 
	For ($y; This.top; This.bottom)
		$row:=[]
		For ($x; This.left; This.right)
			$row.push(This._get($x; $y))
		End for 
		$rows.push($row)
	End for 
	return $rows
	
Function set values($rows : Collection)
	var $x; $y : Integer
	For ($y; 0; $rows.length-1)
		For ($x; 0; $rows[$y].length-1)
			This._set(This.left+$x; This.top+$y; $rows[$y][$x])
		End for 
	End for 
	
	// The first column's values, downwards.
Function get column() : Collection
	var $c : Collection
	var $y : Integer
	$c:=[]
	If (This._none())
		return $c
	End if 
	For ($y; This.top; This.bottom)
		$c.push(This._get(This.left; $y))
	End for 
	return $c
	
Function set column($values : Collection)
	var $y : Integer
	For ($y; 0; $values.length-1)
		This._set(This.left; This.top+$y; $values[$y])
	End for 
	
	// The first cell's formula, with its equals sign; "" when it has none. Setting it copies it to every cell,
	// with its relative references moved.
Function get formula() : Text
	If (This._none())
		return ""
	End if 
	return PV Get cell formula(This.area.ref; This.left; This.top)
	
Function set formula($formula : Text)
	If (This._none())
		return 
	End if 
	PV SET CELL FORMULA(This.area.ref; This.left; This.top; $formula)
	If (This.area._check("PV SET CELL FORMULA"))
		If (This.right>This.left) | (This.bottom>This.top)
			This._keep(Formula(This._fill()))
		End if 
	End if 
	
	// The first cell's value as text; a number in the cell's display format.
Function get text() : Text
	var $v : Variant
	var $i : Integer
	$v:=This.value
	Case of 
		: (Value type($v)=Is text)
			return $v
		: (Value type($v)=Is real) | (Value type($v)=Is longint)
			ARRAY LONGINT($ids; 0)
			ARRAY TEXT($formats; 0)
			PV GET FORMAT LIST(This.area.ref; $ids; $formats)
			$i:=Find in array($ids; PV Get cell property(This.area.ref; This.left; This.top; pv style format num))
			If ($i>0) && ($formats{$i}#"")
				return String($v; $formats{$i})
			End if 
			return String($v)
		: (Value type($v)=Is date) | (Value type($v)=Is time) | (Value type($v)=Is boolean)
			return String($v)
	End case 
	return ""
	
	// A name for the first cell, for formulas and range().
Function name($name : Text) : cs.Range
	If (This._none())
		return This
	End if 
	PV SET CELL NAME(This.area.ref; This.left; This.top; $name; pv replace name)
	This.area._check("PV SET CELL NAME")
	return This
	
	// Links the first cell with a process variable of the database.
Function bind($variable : Text) : cs.Range
	If (This._none())
		return This
	End if 
	PV SET CELL VARIABLE(This.area.ref; This.left; This.top; $variable)
	This.area._check("PV SET CELL VARIABLE")
	return This
	
	// Empties the cells. $what: "values", "formats", "borders" or nothing for all.
Function clear($what : Text) : cs.Range
	If (This._none())
		return This
	End if 
	var $all : Boolean
	$all:=($what="")
	This._keep(Formula(PV SPECIAL CLEAR(This.area.ref; Num($1 | ($2="values")); Num($1 | ($2="values")); Num($1 | ($2="formats")); Num($1 | ($2="borders")))); $all; $what)
	return This
	
	// MARK: - Format
	
Function bold($on : Variant) : cs.Range
	return This._style(pv style text bold; Num(($on=Null) || $on))
	
Function italic($on : Variant) : cs.Range
	return This._style(pv style text italic; Num(($on=Null) || $on))
	
Function underline($on : Variant) : cs.Range
	return This._style(pv style text underline; Num(($on=Null) || $on))
	
	// $size 0 keeps the size.
Function font($name : Text; $size : Integer) : cs.Range
	If (This._none())
		return This
	End if 
	If ($name#"")
		This._style(pv style text font; PV Add font(This.area.ref; $name))
	End if 
	If ($size#0)
		This._style(pv style text size; $size)
	End if 
	return This
	
	// The text's color, see cs.ViewKit.Style.color. $negative is for numbers below zero.
Function color($color : Variant; $negative : Variant) : cs.Range
	This._color($color; [pv style color text odd; pv style color text even; pv style color zero odd; pv style color zero even; pv style color minus odd; pv style color minus even])
	If ($negative#Null)
		This._color($negative; [pv style color minus odd; pv style color minus even])
	End if 
	return This
	
	// The cells' background; $even for every other row.
Function fill($color : Variant; $even : Variant) : cs.Range
	This._color($color; [pv style color back odd; pv style color back even])
	If ($even#Null)
		This._color($even; [pv style color back even])
	End if 
	return This
	
	// $horizontal: "left", "center", "right" or "default"; $vertical: "top", "center" or "bottom".
Function align($horizontal : Text; $vertical : Text) : cs.Range
	var $i : Integer
	If ($horizontal#"")
		$i:=["default"; "left"; "center"; "right"].indexOf($horizontal)
		If ($i<0)
			This.area._error(-1; "Unknown alignment: "+$horizontal; "align")
		Else 
			This._style(pv style hor alignment; $i)
		End if 
	End if 
	If ($vertical#"")
		$i:=["top"; "center"; "bottom"].indexOf($vertical)
		If ($i<0)
			This.area._error(-1; "Unknown alignment: "+$vertical; "align")
		Else 
			This._style(pv style vert alignment; $i+1)
		End if 
	End if 
	return This
	
Function wrap($on : Variant) : cs.Range
	return This._style(pv style automatic word wrap; Num(($on=Null) || $on))
	
	// A display format of 4D, such as "###,##0.00".
Function format($format : Text) : cs.Range
	return This._style(pv style format num; PV Add format(This.area.ref; $format))
	
	// $edges: "all", "frame", "inside", or some of ["left"; "top"; "right"; "bottom"; "horizontal"; "vertical"].
	// $style is a pv border style constant (1 when it is omitted).
Function border($edges : Variant; $style : Variant; $color : Variant) : cs.Range
	If (This._none())
		return This
	End if 
	var $mask : Integer
	var $edge : Text
	var $c : Collection
	$c:=Value type($edges)=Is collection ? $edges : [$edges]
	For each ($edge; $c)
		Case of 
			: ($edge="all")
				$mask:=$mask | 63
			: ($edge="frame")
				$mask:=$mask | 15
			: ($edge="inside")
				$mask:=$mask | 48
			: (["left"; "top"; "right"; "bottom"; "horizontal"; "vertical"].indexOf($edge)>=0)
				$mask:=$mask | (1 << ["left"; "top"; "right"; "bottom"; "horizontal"; "vertical"].indexOf($edge))
			Else 
				This.area._error(-1; "Unknown edge: "+$edge; "border")
		End case 
	End for each 
	PV SET BORDER STYLE(This.area.ref; 63; pv border style none; 0)
	PV SET BORDER STYLE(This.area.ref; $mask; $style=Null ? pv border style 1 : $style; $color=Null ? 0 : cs.Style.me.color($color))
	If (This.area._check("PV SET BORDER STYLE"))
		PV SET RANGE BORDER(This.area.ref; This.left; This.top; This.right; This.bottom)
		This.area._check("PV SET RANGE BORDER")
	End if 
	return This
	
	// Column width in pixels.
Function width($pixels : Integer) : cs.Range
	If (This._none())
		return This
	End if 
	PV SET COLUMNS WIDTH(This.area.ref; This.left; This.right; $pixels)
	This.area._check("PV SET COLUMNS WIDTH")
	return This
	
	// Row height in pixels.
Function height($pixels : Integer) : cs.Range
	If (This._none())
		return This
	End if 
	PV SET ROWS HEIGHT(This.area.ref; This.top; This.bottom; $pixels)
	This.area._check("PV SET ROWS HEIGHT")
	return This
	
Function lock($on : Variant) : cs.Range
	return This._style(pv style locked; Num(($on=Null) || $on))
	
	// MARK: - Actions
	
Function select() : cs.Range
	If (This._none())
		return This
	End if 
	PV SELECT RANGE(This.area.ref; This.left; This.top; This.right; This.bottom; pv selection set)
	This.area._check("PV SELECT RANGE")
	return This
	
	// Sorts the rows on a column (its letters or number). $order: "asc" or "desc".
Function sort($column : Variant; $order : Text) : cs.Range
	If (This._none())
		return This
	End if 
	var $key : Integer
	$key:=Value type($column)=Is text ? cs.Style.me.parse($column+"1").left : $column
	PV SORT ONE(This.area.ref; This.left; This.top; This.right; This.bottom; pv to the bottom; $key; $order="desc" ? 1 : 0)
	This.area._check("PV SORT ONE")
	return This
	
	// The cells as a picture.
Function toPicture() : Picture
	var $p : Picture
	If (This._none())
		return $p
	End if 
	$p:=PV Create picture(This.area.ref; This.left; This.top; This.right; This.bottom; 0)
	This.area._check("PV Create picture")
	return $p
	
	// MARK: - Internal
	
	// range() returns cells 0, 0 when there are none of that name: nothing happens there. A command would
	// take column 0 as every column.
Function _none() : Boolean
	return This.right=0
	
Function _get($x : Integer; $y : Integer) : Variant
	var $r : Integer
	var $d : Date
	var $t : Time
	var $s : Text
	var $p : Picture
	var $n : Real
	$r:=This.area.ref
	Case of 
		: (PV Get cell value type($r; $x; $y)=pv value type string)
			$s:=PV Get cell text value($r; $x; $y)
			return $s
		: (PV Get cell value type($r; $x; $y)=pv value type numeric)
			$n:=PV Get cell num value($r; $x; $y)
			return $n
		: (PV Get cell value type($r; $x; $y)=pv value type date) | (PV Get cell value type($r; $x; $y)=pv value type date time)
			$d:=PV Get cell date value($r; $x; $y)
			return $d
		: (PV Get cell value type($r; $x; $y)=pv value type time)
			$t:=PV Get cell time value($r; $x; $y)
			return $t
		: (PV Get cell value type($r; $x; $y)=pv value type boolean)
			return PV Get cell boolean value($r; $x; $y)=1
		: (PV Get cell value type($r; $x; $y)=pv value type picture)
			$p:=PV Get cell picture value($r; $x; $y)
			return $p
	End case 
	return Null
	
Function _set($x : Integer; $y : Integer; $value : Variant)
	var $r : Integer
	var $type : Integer
	If (This._none())
		return 
	End if 
	$r:=This.area.ref
	$type:=Value type($value)
	Case of 
		: ($type=Is text)
			PV SET CELL TEXT VALUE($r; $x; $y; $value)
		: ($type=Is real) | ($type=Is longint) | ($type=Is integer)
			PV SET CELL NUM VALUE($r; $x; $y; $value)
		: ($type=Is date)
			PV SET CELL DATE VALUE($r; $x; $y; $value)
		: ($type=Is time)
			PV SET CELL TIME VALUE($r; $x; $y; $value)
		: ($type=Is boolean)
			PV SET CELL BOOLEAN VALUE($r; $x; $y; Num($value))
		: ($type=Is picture)
			PV SET CELL PICTURE VALUE($r; $x; $y; $value)
		: ($type=Is null) | ($type=Is undefined)
			PV SET CELL TEXT VALUE($r; $x; $y; "")
		Else 
			This.area._error(-1; "A cell cannot hold this value"; "value")
			return 
	End case 
	This.area._check("PV SET CELL VALUE")
	
Function _style($property : Integer; $value : Integer) : cs.Range
	If (This._none())
		return This
	End if 
	PV SET RANGE PROPERTY(This.area.ref; This.left; This.top; This.right; This.bottom; $property; $value)
	This.area._check("PV SET RANGE PROPERTY")
	return This
	
Function _color($color : Variant; $properties : Collection)
	var $c; $p : Integer
	$c:=cs.Style.me.color($color)
	If ($c<0)
		This.area._error(-1; "Unknown color"; "color")
	Else 
		For each ($p; $properties)
			This._style($p; $c)
		End for each 
	End if 
	
Function _fill()
	If (This.bottom>This.top)
		PV SELECT RANGE(This.area.ref; This.left; This.top; This.left; This.bottom; pv selection set)
		PV EXECUTE COMMAND(This.area.ref; pv cmd edit fill down)
	End if 
	If (This.right>This.left)
		PV SELECT RANGE(This.area.ref; This.left; This.top; This.right; This.bottom; pv selection set)
		PV EXECUTE COMMAND(This.area.ref; pv cmd edit fill right)
	End if 
	
	// Runs something on these cells through the selection, and gives the user's selection back.
Function _keep($do : 4D.Function; $first : Variant; $second : Variant)
	var $x; $y : Integer
	PV GET CURRENT CELL(This.area.ref; $x; $y)
	ARRAY LONGINT($l; 0)
	ARRAY LONGINT($t; 0)
	ARRAY LONGINT($r; 0)
	ARRAY LONGINT($b; 0)
	PV GET SELECTED RANGES LIST(This.area.ref; $l; $t; $r; $b)
	This.select()
	$do.call(This; $first; $second)
	This.area._check("PV EXECUTE COMMAND")
	PV GOTO CELL(This.area.ref; $x; $y)
	If (Size of array($l)=0)
		PV SELECT ALL(This.area.ref; 1)  // nothing selected
	Else 
		PV SELECT RANGES LIST(This.area.ref; $l; $t; $r; $b; pv selection set)
	End if 
