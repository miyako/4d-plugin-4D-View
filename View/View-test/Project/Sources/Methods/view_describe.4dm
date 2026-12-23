//%attributes = {"invisible":true}
#DECLARE($t : Text; $d : Date; $b : Boolean) : Text
return $t+"/"+String(Year of($d))+"/"+String($b)
