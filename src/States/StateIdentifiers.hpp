#ifndef DRAWATTACK_STATEIDENTIFIERS_HPP
#define DRAWATTACK_STATEIDENTIFIERS_HPP

namespace DrawAttack {
	namespace States {
		enum ID {
			None,
			Title,
			Menu,
			ServerSelect,
			ServerSource,
			ManualServer,
			NameSelect,
			Play,
			Loading,
			ColorPicker,
			Pause,
			TransitionMessage,
		    RoomHub,
};
	}
}

#endif // DRAWATTACK_STATEIDENTIFIERS_HPP
