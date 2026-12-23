//%attributes = {"invisible":true}
// A failed check stops the run and says which one.
#DECLARE($ok : Boolean; $what : Text)
If (Not($ok))
	var $text : Text
	var $error : Integer
	PV GET LAST ERROR(0; $error; $text)
	LOG EVENT(Into system standard outputs; "FAIL "+Call chain[1].name+" line "+String(Call chain[1].line)+": "+$what+" (error "+String($error)+" "+$text+")\n"; Error message)
	ASSERT(False; $what)
	ABORT
End if 
