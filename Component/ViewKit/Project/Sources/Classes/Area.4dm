// A spreadsheet: an area on a form (pass its variable) or an offscreen area (pass nothing). A failed
// call adds {code; message; command} to .errors and returns as usual, so a sequence of calls can
// be checked once at the end.
//   $area:=cs.ViewKit.Area.new()
//   $area.fill("A1"; ds.Product.all(); [{path: "name"; title: "Product"}; {path: "price"; format: "###,##0.00"}])
//   $area.save(File("/RESOURCES/products.xlsx"))
//   $area.close()
property ref : Integer
property offscreen : Boolean
property errors : Collection

Class constructor($ref : Integer)
	This.errors:=[]
	If ($ref#0)
		This.ref:=$ref
		This.offscreen:=False
	Else 
		This.ref:=PV New offscreen area
		This.offscreen:=True
		This._check("PV New offscreen area")
	End if 
	
	// Deletes an offscreen area. An area on a form belongs to its form.
Function close()
	If (This.offscreen)
		PV DELETE OFFSCREEN AREA(This.ref)
		This._check("PV DELETE OFFSCREEN AREA")
	End if 
	
	// True when no call has failed.
Function get ok() : Boolean
	return This.errors.length=0
	
Function clearErrors() : cs.Area
	This.errors:=[]
	return This
	
	// MARK: - Documents
	
	// An empty document in place of the area's.
Function clear() : cs.Area
	PV EXECUTE COMMAND(This.ref; pv cmd file new)
	This._check("PV EXECUTE COMMAND")
	return This
	
	// Opens a workbook (.xlsx), or .csv, .txt or .slk. $options: {trust: True} lets the document call the
	// project's methods and variables; without it a file cannot.
Function open($file : 4D.File; $options : Object) : cs.Area
	PV OPEN DOCUMENT(This.ref; $file.platformPath; 0)
	This._check("PV OPEN DOCUMENT")
	If (Bool($options.trust))
		This.trusted:=True
	End if 
	return This
	
	// Saves in the format of the file's extension: .xlsx, .csv, .txt, .slk, .html, .pdf, .png, .jpg or .svg.
Function save($file : 4D.File) : cs.Area
	var $format : Integer
	$format:=This._format($file.extension)
	Case of 
		: ($format<0)
			This._error(-1; "Unknown file extension: "+$file.extension; "save")
		: ($format=pv view)
			PV SAVE DOCUMENT(This.ref; $file.platformPath; 0; 1; $format)
			This._check("PV SAVE DOCUMENT")
		Else 
			PV EXPORT(This.ref; $file.platformPath; 1; $format)
			This._check("PV EXPORT")
	End case 
	return This
	
	// The document as a workbook, to keep in a field or an attribute.
Function toBlob() : 4D.Blob
	var $blob : Blob
	$blob:=PV Area to blob(This.ref)
	This._check("PV Area to blob")
	return 4D.Blob.new($blob)
	
Function fromBlob($blob : 4D.Blob) : cs.Area
	var $b : Blob
	$b:=$blob
	PV BLOB TO AREA(This.ref; $b)
	This._check("PV BLOB TO AREA")
	return This
	
	// Whether formulas and links may use the project's methods and variables. False after open().
Function get trusted() : Boolean
	return PV Get document property(This.ref; pv no external call)=0
	
Function set trusted($yes : Boolean)
	PV SET DOCUMENT PROPERTY(This.ref; pv no external call; $yes ? 0 : 1)
	This._check("PV SET DOCUMENT PROPERTY")
	
	// Whether the user or the program changed the document since it was opened or saved.
Function get modified() : Boolean
	return PV Get document property(This.ref; pv document modified)=1
	
	// What the opened file held and the document does not: {sheets; kept; lost; warnings}. Each item of lost
	// has a kind for code and a text. Saving under the same name would lose it.
Function get report() : Object
	return PV Get document report(This.ref)
	
	// MARK: - Cells
	
	// range("B2"), range("A1:C10"), range("Total") (a cell name) or range(2; 2; 3; 10).
Function range($left : Variant; $top : Integer; $right : Integer; $bottom : Integer) : cs.Range
	var $o : Object
	If (Value type($left)#Is text)
		return cs.Range.new(This; $left; $top; $right=0 ? $left : $right; $bottom=0 ? $top : $bottom)
	End if 
	$o:=This.names()[$left]
	If ($o=Null)
		$o:=cs.Style.me.parse($left)
	End if 
	If ($o=Null)
		This._error(-1; "No cells are called "+$left; "range")
		return cs.Range.new(This; 0; 0; 0; 0)  // no cells
	End if 
	If ($o.bottom=0)
		$o.bottom:=PV Get document property(This.ref; pv row count)
	End if 
	If ($o.right=0)
		$o.right:=PV Get document property(This.ref; pv column count)
	End if 
	return cs.Range.new(This; $o.left; $o.top; $o.right; $o.bottom)
	
	// {Total: {left; top; right; bottom}; …} for the named cells.
Function names() : Object
	var $o : Object
	var $i : Integer
	ARRAY LONGINT($columns; 0)
	ARRAY LONGINT($rows; 0)
	ARRAY TEXT($names; 0)
	PV GET CELL NAME LIST(This.ref; $columns; $rows; $names)
	$o:={}
	For ($i; 1; Size of array($names))
		$o[$names{$i}]:={left: $columns{$i}; top: $rows{$i}; right: $columns{$i}; bottom: $rows{$i}}
	End for 
	return $o
	
	// The selected ranges.
Function get selection() : Collection
	var $c : Collection
	var $i : Integer
	ARRAY LONGINT($l; 0)
	ARRAY LONGINT($t; 0)
	ARRAY LONGINT($r; 0)
	ARRAY LONGINT($b; 0)
	PV GET SELECTED RANGES LIST(This.ref; $l; $t; $r; $b)
	This._check("PV GET SELECTED RANGES LIST")
	$c:=[]
	For ($i; 1; Size of array($l))
		$c.push(cs.Range.new(This; $l{$i}; $t{$i}; $r{$i}; $b{$i}))
	End for 
	return $c
	
	// Writes a collection or an entity selection as a table, titles first, and returns its cells.
	// $columns: [{path; title; format; width; align; total}], or names. total: "sum", "average", "min", "max" or "count".
Function fill($at : Variant; $data : Variant; $columns : Collection) : cs.Range
	var $start; $all : cs.Range
	var $column : Object
	var $c : Variant
	var $values : Collection
	var $x; $y; $n; $i : Integer
	var $where; $last : Text
	var $row : Object
	var $function : Integer
	$start:=This.range($at)
	If ($start.right=0)
		return $start
	End if 
	$x:=$start.left
	$n:=$data.length
	For each ($c; $columns)
		$column:=Value type($c)=Is object ? $c : {path: $c}
		This.range($x; $start.top).value:=$column.title=Null ? $column.path : $column.title
		$values:=[]
		For each ($row; $data)
			$values.push(This._path($row; $column.path))
		End for each 
		$y:=$start.top+1
		If ($n>0)
			This.range($x; $y; $x; $y+$n-1).column:=$values
		End if 
		If ($column.total#Null) & ($n>0)
			$where:=cs.Style.me.letters($x)
			$last:={sum: "Sum"; average: "Average"; min: "Min"; max: "Max"; count: "Count"}[$column.total]
			If ($last="")
				This._error(-1; "Unknown total: "+String($column.total); "fill")
			Else 
				This.range($x; $y+$n).formula:="="+$last+"("+$where+String($y)+":"+$where+String($y+$n-1)+")"
			End if 
		End if 
		If ($column.format#Null) & ($n>0)
			This.range($x; $y; $x; $y+$n).format($column.format)
		End if 
		If ($column.width#Null)
			PV SET COLUMNS WIDTH(This.ref; $x; $x; $column.width)
		End if 
		If ($column.align#Null)
			This.range($x; $start.top; $x; $y+$n).align($column.align)
		End if 
		$x+=1
	End for each 
	return This.range($start.left; $start.top; $x-1; $start.top+$n)
	
Function _path($row : Object; $path : Text) : Variant
	var $o : Variant
	var $part : Text
	$o:=$row
	For each ($part; Split string($path; "."))
		If ($o=Null)
			return Null
		End if 
		$o:=$o[$part]
	End for each 
	return $o
	
	// MARK: - Output
	
	// $options: {landscape; scale; margins (points); grid; headers; repeatRows; file (a PDF); copies}.
Function print($options : Object) : cs.Area
	var $o : Object
	var $file : 4D.File
	var $p : Integer
	$o:=$options=Null ? {} : $options
	If ($o.landscape#Null)
		PV SET PRINT PROPERTY(This.ref; pv print orientation; $o.landscape ? pv landscape orientation : pv portrait orientation; "")
	End if 
	If ($o.scale#Null)
		PV SET PRINT PROPERTY(This.ref; pv print scale; $o.scale; "")
	End if 
	If ($o.margins#Null)
		For each ($p; [pv print left margin; pv print top margin; pv print right margin; pv print bottom margin])
			PV SET PRINT PROPERTY(This.ref; $p; $o.margins; "")
		End for each 
	End if 
	If ($o.grid#Null)
		PV SET PRINT PROPERTY(This.ref; pv print grid; Num($o.grid); "")
	End if 
	If ($o.headers#Null)
		PV SET PRINT PROPERTY(This.ref; pv print headers; Num($o.headers); "")
	End if 
	If ($o.repeatRows#Null)
		PV SET PRINT PROPERTY(This.ref; pv print repeat first row; 1; "")
		PV SET PRINT PROPERTY(This.ref; pv print repeat last row; $o.repeatRows; "")
	End if 
	If ($o.copies#Null)
		PV SET PRINT PROPERTY(This.ref; pv print number copies; $o.copies; "")
	End if 
	If ($o.file#Null)
		$file:=$o.file
		PV SET PRINT PROPERTY(This.ref; pv print destination; pv destination PDF file; $file.platformPath)
	End if 
	This._check("PV SET PRINT PROPERTY")
	PV PRINT(This.ref)
	This._check("PV PRINT")
	return This
	
	// MARK: - Internal
	
Function _format($extension : Text) : Integer
	Case of 
		: ($extension=".xlsx")
			return pv view
		: ($extension=".csv")
			return pv csv
		: ($extension=".txt")
			return pv tab tab return
		: ($extension=".slk")
			return pv sylk
		: ($extension=".html") | ($extension=".htm")
			return pv html
		: ($extension=".pdf")
			return pv pdf
		: ($extension=".png")
			return pv png
		: ($extension=".jpg") | ($extension=".jpeg")
			return pv jpeg
		: ($extension=".svg")
			return pv svg
	End case 
	return -1
	
Function _error($code : Integer; $message : Text; $command : Text)
	This.errors.push({code: $code; message: $message; command: $command})
	
	// Adds the error of the last command, if any. Returns True when there was none.
Function _check($command : Text) : Boolean
	var $code : Integer
	var $message : Text
	PV GET LAST ERROR(This.ref; $code; $message)
	If ($code#0)
		This._error($code; $message; $command)
	End if 
	return $code=0
