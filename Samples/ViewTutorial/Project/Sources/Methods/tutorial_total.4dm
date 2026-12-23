//%attributes = {}
// The calculated column of lesson 5. 4D View asks for $count rows from row $first.
#DECLARE($area : Integer; $column : Integer; $type : Integer; $values : Pointer; $first : Integer; $count : Integer)
var $i : Integer
For ($i; 1; $count)
	GOTO SELECTED RECORD([Sales]; $first+$i-1)
	$values->{$i}:=[Sales]quantity*[Sales]price
End for 
