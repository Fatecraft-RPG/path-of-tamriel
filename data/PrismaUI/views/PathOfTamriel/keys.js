// Skyrim's key numbers, the browser's names for the same keys, and what to call them.
'use strict';
const KEYS = (() => {
	const list = [[1, 'Escape', 'Esc'], [12, 'Minus', '-'], [13, 'Equal', '='], [14, 'Backspace', 'Backspace'], [15, 'Tab', 'Tab'], [26, 'BracketLeft', '['], [27, 'BracketRight', ']'], [28, 'Enter', 'Enter'],
		[29, 'ControlLeft', 'Left Ctrl'], [39, 'Semicolon', ';'], [40, 'Quote', "'"], [41, 'Backquote', '`'], [42, 'ShiftLeft', 'Left Shift'], [43, 'Backslash', '\\'], [51, 'Comma', ','], [52, 'Period', '.'], [53, 'Slash', '/'],
		[54, 'ShiftRight', 'Right Shift'], [55, 'NumpadMultiply', 'Num *'], [56, 'AltLeft', 'Left Alt'], [57, 'Space', 'Space'], [58, 'CapsLock', 'Caps Lock'], [69, 'NumLock', 'Num Lock'], [70, 'ScrollLock', 'Scroll Lock'],
		[74, 'NumpadSubtract', 'Num -'], [78, 'NumpadAdd', 'Num +'], [83, 'NumpadDecimal', 'Num .'], [87, 'F11', 'F11'], [88, 'F12', 'F12'], [156, 'NumpadEnter', 'Num Enter'], [157, 'ControlRight', 'Right Ctrl'],
		[181, 'NumpadDivide', 'Num /'], [184, 'AltRight', 'Right Alt'], [199, 'Home', 'Home'], [200, 'ArrowUp', 'Up'], [201, 'PageUp', 'Page Up'], [203, 'ArrowLeft', 'Left'], [205, 'ArrowRight', 'Right'], [207, 'End', 'End'],
		[208, 'ArrowDown', 'Down'], [209, 'PageDown', 'Page Down'], [210, 'Insert', 'Insert'], [211, 'Delete', 'Delete'],
		[256, '', 'Left mouse'], [257, '', 'Right mouse'], [258, '', 'Middle mouse'], [259, '', 'Mouse 4'], [260, '', 'Mouse 5'], [261, '', 'Mouse 6'], [262, '', 'Mouse 7'], [263, '', 'Mouse 8'], [264, '', 'Wheel up'], [265, '', 'Wheel down'],
		[266, '', 'Pad up'], [267, '', 'Pad down'], [268, '', 'Pad left'], [269, '', 'Pad right'], [270, '', 'Pad Start'], [271, '', 'Pad Back'], [272, '', 'Left stick'], [273, '', 'Right stick'], [274, '', 'Left shoulder'], [275, '', 'Right shoulder'],
		[276, '', 'Pad A'], [277, '', 'Pad B'], [278, '', 'Pad X'], [279, '', 'Pad Y'], [280, '', 'Left trigger'], [281, '', 'Right trigger']];
	const row = (start, letters, code) => [...letters].forEach((c, i) => list.push([start + i, code + c, c]));
	row(2, '1234567890', 'Digit'); row(16, 'QWERTYUIOP', 'Key'); row(30, 'ASDFGHJKL', 'Key'); row(44, 'ZXCVBNM', 'Key');
	for (let i = 1; i <= 10; ++i) list.push([58 + i, 'F' + i, 'F' + i]);
	[[71, 7], [72, 8], [73, 9], [75, 4], [76, 5], [77, 6], [79, 1], [80, 2], [81, 3], [82, 0]].forEach(([k, n]) => list.push([k, 'Numpad' + n, 'Num ' + n]));
	return list;
})();
const keyName = code => !code ? t('none') : (KEYS.find(k => k[0] === code) || [0, 0, 'Key ' + code])[2];
const keyCode = name => (KEYS.find(k => k[1] && k[1] === name) || [0])[0];
