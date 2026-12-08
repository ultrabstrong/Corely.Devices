from corely.action import Action


class PrintMessage(Action):
	def __init__(self, message, off_message=None):
		self.message = message
		self.off_message = off_message

	def on(self):
		if self.message:
			print(self.message)

	def off(self):
		if self.off_message:
			print(self.off_message)
