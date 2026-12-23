Case of 
	: (Form event code=On Load)
		Form._ref:=OBJECT Get value("pv_window")
	: (Form event code=On Close Box)
		CANCEL
End case 
