Case of 
	: (Form event code=On Load)
		record.step:=0
		SET TIMER(20)
	: (Form event code=On Timer)
		record.step+=1
		Case of 
			: (record.step=1)
				record.values.push(PV Get cell num value(sheet; 1; 1))
				If (record.adding)
					[Budgets]name:="Plan"
					PV SET CELL NUM VALUE(sheet; 1; 1; record.values.length*10)
				End if 
			: (record.step=2)
				gui_shot("gui_record_"+String(record.values.length))
				ACCEPT
		End case 
End case 
