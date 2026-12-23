//%attributes = {}
// Called by a formula in lesson 2.
#DECLARE($amount : Real) : Text
Case of 
	: ($amount<100)
		return "less than a hundred"
	: ($amount<1000)
		return String(Int($amount/100))+" hundred and something"
End case 
return "a lot"
