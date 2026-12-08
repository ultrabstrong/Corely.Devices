class _Ble:
	def __init__(self):
		self.handler = None

	def irq(self, handler):
		self.handler = handler


ble = _Ble()


def ble_irq(event, data):
	if event == 'boom':
		raise MemoryError("no heap")
	return event
