//%attributes = {}
// The button of lesson 6.
#DECLARE($area : Integer; $column : Integer; $row : Integer)
PV SET CELL TEXT VALUE($area; 3; 3; "Sent at "+String(Current time; HH MM SS))
