//%attributes = {"invisible":true}
// A calculated column: $4 points to an array for the rows from $5 on.
#DECLARE($area : Integer; $column : Integer; $type : Integer; $values : Pointer; $first : Integer; $count : Integer)
var $i : Integer
For ($i; 1; $count)
	If ($type=Is text)
		$values->{$i}:="Row "+String($first+$i-1)
	Else 
		$values->{$i}:=($first+$i-1)*1.5
	End if 
End for 
