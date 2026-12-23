//%attributes = {}
// Restores the print settings saved by tutorial_pdf.
#DECLARE($saved : Object)
SET PRINT OPTION(Destination option; $saved.destination; $saved.path)
If (Is Windows) & (String($saved.printer)#"")
	SET CURRENT PRINTER($saved.printer)
End if
var $size; $last; $tries : Integer
$last:=-1
For ($tries; 1; 50)
	$size:=(Test path name($saved.pdf)=Is a document) ? Get document size($saved.pdf) : 0
	If (($size>0) & ($size=$last))
		break
	End if
	$last:=$size
	DELAY PROCESS(Current process; 12)
End for
