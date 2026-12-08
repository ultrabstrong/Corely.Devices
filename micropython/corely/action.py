import asyncio


class Action:
	def on(self):
		raise NotImplementedError("Subclasses must implement on()")

	def off(self):
		raise NotImplementedError("Subclasses must implement off()")


class TaskAction(Action):
	def __init__(self):
		self._task = None
		self._generation = 0

	@property
	def is_on(self):
		return self._task is not None

	def on(self):
		if self._task is not None:
			return
		self._generation += 1
		self._task = asyncio.create_task(self._run_wrapped(self._generation))

	def off(self):
		task = self._task
		self._task = None
		self._generation += 1
		if task is not None:
			task.cancel()
		self.cleanup()

	async def run(self):
		raise NotImplementedError("Subclasses must implement run()")

	def cleanup(self):
		pass

	async def _run_wrapped(self, generation):
		try:
			await self.run()
		except asyncio.CancelledError:
			pass
		finally:
			if generation == self._generation:
				self._task = None
				self.cleanup()


class ActionGroup(Action):
	def __init__(self, *actions):
		self.actions = actions

	def on(self):
		for action in self.actions:
			action.on()

	def off(self):
		for action in self.actions:
			action.off()


class ActionCycler(Action):
	def __init__(self, actions):
		self.actions = actions
		self.current_index = 0
		self._on = False

	@property
	def current(self):
		return self.actions[self.current_index]

	@property
	def is_on(self):
		return self._on

	def on(self):
		if not self._on:
			self._on = True
			self.current.on()

	def off(self):
		if self._on:
			self._on = False
			self.current.off()

	def move_next(self):
		if not self._on:
			self.on()
			return

		self.current.off()
		self.current_index = (self.current_index + 1) % len(self.actions)
		self.current.on()
