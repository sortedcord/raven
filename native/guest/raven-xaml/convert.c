/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Converting the text of a XAML attribute into a value of the type a member holds, as XAML's type converters do, after the XAML
 * documentation of each type's attribute syntax.
 *
 * - String and Object take the text as a string; Char16 a single character.
 * - Double and Single take a number, or "Auto" (NaN, as FrameworkElement.Width's documentation says of it), "NaN", "Infinity" and
 *   "-Infinity"; the integers take a decimal number; Boolean takes "True" or "False". Letter case does not matter in names.
 * - An enumeration takes the name of one of its values, or its number; a set of flags takes names separated by commas.
 * - Thickness takes one, two or four lengths (all sides; left and right, top and bottom; left, top, right, bottom); CornerRadius one or
 *   four; Point and Size two numbers, Rect four; GridLength "Auto", a number of pixels, "*" or a number of stars ("2*"); the numbers are
 *   separated by commas or spaces.
 * - Windows.UI.Color takes #RGB, #ARGB, #RRGGBB or #AARRGGBB in hexadecimal, or the name of one of the named colors of
 *   Windows.UI.Colors; a Brush takes a color, and is a SolidColorBrush of it.
 * - FontFamily takes the family's name, and is a FontFamily of it.
 * - FontWeight takes the name of one of Windows.UI.Text.FontWeights, or a number from 1 to 999.
 * - An IReference<T> takes what T does.
 * Other types are not converted yet: E_NOTIMPL, with the type named in the trace. Text a converter does not take is E_INVALIDARG. */
#include "xaml.h"
#include "xaml_tables.h"
#include <stdint.h>

struct named_color {
	const WCHAR *name;
	UINT32 argb;
};

/* Windows.UI.Colors */
static const struct named_color named_colors[] = {
	{L"AliceBlue", 0xFFF0F8FF}, {L"AntiqueWhite", 0xFFFAEBD7}, {L"Aqua", 0xFF00FFFF}, {L"Aquamarine", 0xFF7FFFD4}, {L"Azure", 0xFFF0FFFF},
	{L"Beige", 0xFFF5F5DC}, {L"Bisque", 0xFFFFE4C4}, {L"Black", 0xFF000000}, {L"BlanchedAlmond", 0xFFFFEBCD}, {L"Blue", 0xFF0000FF},
	{L"BlueViolet", 0xFF8A2BE2}, {L"Brown", 0xFFA52A2A}, {L"BurlyWood", 0xFFDEB887}, {L"CadetBlue", 0xFF5F9EA0}, {L"Chartreuse", 0xFF7FFF00},
	{L"Chocolate", 0xFFD2691E}, {L"Coral", 0xFFFF7F50}, {L"CornflowerBlue", 0xFF6495ED}, {L"Cornsilk", 0xFFFFF8DC}, {L"Crimson", 0xFFDC143C},
	{L"Cyan", 0xFF00FFFF}, {L"DarkBlue", 0xFF00008B}, {L"DarkCyan", 0xFF008B8B}, {L"DarkGoldenrod", 0xFFB8860B}, {L"DarkGray", 0xFFA9A9A9},
	{L"DarkGreen", 0xFF006400}, {L"DarkKhaki", 0xFFBDB76B}, {L"DarkMagenta", 0xFF8B008B}, {L"DarkOliveGreen", 0xFF556B2F},
	{L"DarkOrange", 0xFFFF8C00}, {L"DarkOrchid", 0xFF9932CC}, {L"DarkRed", 0xFF8B0000}, {L"DarkSalmon", 0xFFE9967A},
	{L"DarkSeaGreen", 0xFF8FBC8F}, {L"DarkSlateBlue", 0xFF483D8B}, {L"DarkSlateGray", 0xFF2F4F4F}, {L"DarkTurquoise", 0xFF00CED1},
	{L"DarkViolet", 0xFF9400D3}, {L"DeepPink", 0xFFFF1493}, {L"DeepSkyBlue", 0xFF00BFFF}, {L"DimGray", 0xFF696969},
	{L"DodgerBlue", 0xFF1E90FF}, {L"Firebrick", 0xFFB22222}, {L"FloralWhite", 0xFFFFFAF0}, {L"ForestGreen", 0xFF228B22},
	{L"Fuchsia", 0xFFFF00FF}, {L"Gainsboro", 0xFFDCDCDC}, {L"GhostWhite", 0xFFF8F8FF}, {L"Gold", 0xFFFFD700}, {L"Goldenrod", 0xFFDAA520},
	{L"Gray", 0xFF808080}, {L"Green", 0xFF008000}, {L"GreenYellow", 0xFFADFF2F}, {L"Honeydew", 0xFFF0FFF0}, {L"HotPink", 0xFFFF69B4},
	{L"IndianRed", 0xFFCD5C5C}, {L"Indigo", 0xFF4B0082}, {L"Ivory", 0xFFFFFFF0}, {L"Khaki", 0xFFF0E68C}, {L"Lavender", 0xFFE6E6FA},
	{L"LavenderBlush", 0xFFFFF0F5}, {L"LawnGreen", 0xFF7CFC00}, {L"LemonChiffon", 0xFFFFFACD}, {L"LightBlue", 0xFFADD8E6},
	{L"LightCoral", 0xFFF08080}, {L"LightCyan", 0xFFE0FFFF}, {L"LightGoldenrodYellow", 0xFFFAFAD2}, {L"LightGray", 0xFFD3D3D3},
	{L"LightGreen", 0xFF90EE90}, {L"LightPink", 0xFFFFB6C1}, {L"LightSalmon", 0xFFFFA07A}, {L"LightSeaGreen", 0xFF20B2AA},
	{L"LightSkyBlue", 0xFF87CEFA}, {L"LightSlateGray", 0xFF778899}, {L"LightSteelBlue", 0xFFB0C4DE}, {L"LightYellow", 0xFFFFFFE0},
	{L"Lime", 0xFF00FF00}, {L"LimeGreen", 0xFF32CD32}, {L"Linen", 0xFFFAF0E6}, {L"Magenta", 0xFFFF00FF}, {L"Maroon", 0xFF800000},
	{L"MediumAquamarine", 0xFF66CDAA}, {L"MediumBlue", 0xFF0000CD}, {L"MediumOrchid", 0xFFBA55D3}, {L"MediumPurple", 0xFF9370DB},
	{L"MediumSeaGreen", 0xFF3CB371}, {L"MediumSlateBlue", 0xFF7B68EE}, {L"MediumSpringGreen", 0xFF00FA9A},
	{L"MediumTurquoise", 0xFF48D1CC}, {L"MediumVioletRed", 0xFFC71585}, {L"MidnightBlue", 0xFF191970}, {L"MintCream", 0xFFF5FFFA},
	{L"MistyRose", 0xFFFFE4E1}, {L"Moccasin", 0xFFFFE4B5}, {L"NavajoWhite", 0xFFFFDEAD}, {L"Navy", 0xFF000080}, {L"OldLace", 0xFFFDF5E6},
	{L"Olive", 0xFF808000}, {L"OliveDrab", 0xFF6B8E23}, {L"Orange", 0xFFFFA500}, {L"OrangeRed", 0xFFFF4500}, {L"Orchid", 0xFFDA70D6},
	{L"PaleGoldenrod", 0xFFEEE8AA}, {L"PaleGreen", 0xFF98FB98}, {L"PaleTurquoise", 0xFFAFEEEE}, {L"PaleVioletRed", 0xFFDB7093},
	{L"PapayaWhip", 0xFFFFEFD5}, {L"PeachPuff", 0xFFFFDAB9}, {L"Peru", 0xFFCD853F}, {L"Pink", 0xFFFFC0CB}, {L"Plum", 0xFFDDA0DD},
	{L"PowderBlue", 0xFFB0E0E6}, {L"Purple", 0xFF800080}, {L"Red", 0xFFFF0000}, {L"RosyBrown", 0xFFBC8F8F}, {L"RoyalBlue", 0xFF4169E1},
	{L"SaddleBrown", 0xFF8B4513}, {L"Salmon", 0xFFFA8072}, {L"SandyBrown", 0xFFF4A460}, {L"SeaGreen", 0xFF2E8B57}, {L"SeaShell", 0xFFFFF5EE},
	{L"Sienna", 0xFFA0522D}, {L"Silver", 0xFFC0C0C0}, {L"SkyBlue", 0xFF87CEEB}, {L"SlateBlue", 0xFF6A5ACD}, {L"SlateGray", 0xFF708090},
	{L"Snow", 0xFFFFFAFA}, {L"SpringGreen", 0xFF00FF7F}, {L"SteelBlue", 0xFF4682B4}, {L"Tan", 0xFFD2B48C}, {L"Teal", 0xFF008080},
	{L"Thistle", 0xFFD8BFD8}, {L"Tomato", 0xFFFF6347}, {L"Transparent", 0x00FFFFFF}, {L"Turquoise", 0xFF40E0D0}, {L"Violet", 0xFFEE82EE},
	{L"Wheat", 0xFFF5DEB3}, {L"White", 0xFFFFFFFF}, {L"WhiteSmoke", 0xFFF5F5F5}, {L"Yellow", 0xFFFFFF00}, {L"YellowGreen", 0xFF9ACD32},
};

/* Windows.UI.Text.FontWeights */
static const struct {
	const WCHAR *name;
	UINT16 weight;
} font_weights[] = {{L"Thin", 100}, {L"ExtraLight", 200}, {L"Light", 300}, {L"SemiLight", 350}, {L"Normal", 400}, {L"Medium", 500},
	{L"SemiBold", 600}, {L"Bold", 700}, {L"ExtraBold", 800}, {L"Black", 900}, {L"ExtraBlack", 950}};

static BOOL same_name(const WCHAR *text, int length, const WCHAR *name)
{
	return same_text(text, length, name, -1, TRUE);
}

static BOOL space(WCHAR c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; }

/* The text without the white space around it. */
static const WCHAR *trimmed(const WCHAR *text, int *length)
{
	int end = lstrlenW(text);
	while (*text && space(*text))
		++text, --end;
	while (end > 0 && space(text[end - 1]))
		--end;
	*length = end;
	return text;
}

/* A decimal number with an optional sign, fraction and exponent, read from the start of the text; the end of what it read. */
static const WCHAR *read_number(const WCHAR *text, const WCHAR *end, DOUBLE *out)
{
	const WCHAR *at = text;
	BOOL negative = FALSE, digits = FALSE;
	DOUBLE value = 0, scale = 1;
	if (at < end && (*at == L'+' || *at == L'-'))
		negative = *at++ == L'-';
	for (; at < end && *at >= L'0' && *at <= L'9'; ++at, digits = TRUE)
		value = value * 10 + (*at - L'0');
	if (at < end && *at == L'.')
		for (++at; at < end && *at >= L'0' && *at <= L'9'; ++at, digits = TRUE)
			value += (*at - L'0') * (scale /= 10);
	if (!digits)
		return NULL;
	if (at < end && (*at == L'e' || *at == L'E')) {
		const WCHAR *exponent_at = at + 1;
		BOOL exponent_negative = FALSE;
		int exponent = 0;
		if (exponent_at < end && (*exponent_at == L'+' || *exponent_at == L'-'))
			exponent_negative = *exponent_at++ == L'-';
		if (exponent_at < end && *exponent_at >= L'0' && *exponent_at <= L'9') {
			for (; exponent_at < end && *exponent_at >= L'0' && *exponent_at <= L'9'; ++exponent_at)
				exponent = exponent < 1000 ? exponent * 10 + (*exponent_at - L'0') : exponent;
			while (exponent--)
				value = exponent_negative ? value / 10 : value * 10;
			at = exponent_at;
		}
	}
	*out = negative ? -value : value;
	return at;
}

static HRESULT parse_double(const WCHAR *text, int length, DOUBLE *out)
{
	static const union {
		UINT64 bits;
		DOUBLE value;
	} nan = {0x7ff8000000000000ULL}, infinity = {0x7ff0000000000000ULL};
	if (same_name(text, length, L"Auto") || same_name(text, length, L"NaN"))
		*out = nan.value;
	else if (same_name(text, length, L"Infinity"))
		*out = infinity.value;
	else if (same_name(text, length, L"-Infinity"))
		*out = -infinity.value;
	else if (read_number(text, text + length, out) != text + length)
		return E_INVALIDARG;
	return S_OK;
}

static HRESULT parse_integer(const WCHAR *text, int length, INT64 low, INT64 high, INT64 *out)
{
	BOOL negative = length && text[0] == L'-';
	int at = length && (text[0] == L'-' || text[0] == L'+');
	INT64 value = 0;
	if (at == length)
		return E_INVALIDARG;
	for (; at < length; ++at) {
		if (text[at] < L'0' || text[at] > L'9' || value > (high + 1) / 10 + 1)
			return E_INVALIDARG;
		value = value * 10 + (text[at] - L'0');
	}
	value = negative ? -value : value;
	if (value < low || value > high)
		return E_INVALIDARG;
	*out = value;
	return S_OK;
}

/* Up to count numbers separated by commas or white space; how many there were. */
static HRESULT parse_list(const WCHAR *text, int length, DOUBLE *values, int count, int *found)
{
	const WCHAR *at = text, *end = text + length;
	*found = 0;
	while (at < end) {
		if (*found == count)
			return E_INVALIDARG;
		const WCHAR *next = read_number(at, end, &values[*found]);
		if (!next)
			return E_INVALIDARG;
		++*found;
		at = next;
		while (at < end && space(*at))
			++at;
		if (at < end && *at == L',') {
			++at;
			while (at < end && space(*at))
				++at;
			if (at == end)
				return E_INVALIDARG;
		}
	}
	return *found ? S_OK : E_INVALIDARG;
}

static HRESULT parse_color(const WCHAR *text, int length, UINT32 *out)
{
	if (length && text[0] == L'#') {
		UINT32 value = 0;
		for (int at = 1; at < length; ++at) {
			WCHAR c = text[at];
			int digit = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
			if (digit < 0)
				return E_INVALIDARG;
			value = value << 4 | (UINT32)digit;
		}
		switch (length - 1) {
		case 3:
			value |= 0xF000;
			/* fall through */
		case 4:
			*out = (value >> 12 & 0xF) * 0x11000000 | (value >> 8 & 0xF) * 0x110000 | (value >> 4 & 0xF) * 0x1100 | (value & 0xF) * 0x11;
			return S_OK;
		case 6:
			*out = 0xFF000000 | value;
			return S_OK;
		case 8:
			*out = value;
			return S_OK;
		}
		return E_INVALIDARG;
	}
	for (size_t index = 0; index < ARRAYSIZE(named_colors); ++index)
		if (same_name(text, length, named_colors[index].name)) {
			*out = named_colors[index].argb;
			return S_OK;
		}
	return E_INVALIDARG;
}

static HRESULT parse_enum(const struct xaml_enum *type, const WCHAR *text, int length, INT32 *out)
{
	const struct xaml_enum_value *values = enum_values(type);
	INT64 number;
	if (length && ((text[0] >= L'0' && text[0] <= L'9') || text[0] == L'-') &&
		SUCCEEDED(parse_integer(text, length, type->flags ? 0 : INT32_MIN, type->flags ? UINT32_MAX : INT32_MAX, &number))) {
		*out = (INT32)number;
		return S_OK;
	}
	INT32 result = 0;
	int start = 0;
	while (start <= length) {
		int stop = start;
		while (stop < length && text[stop] != L',')
			++stop;
		if (stop < length && !type->flags)
			return E_INVALIDARG;
		int first = start, last = stop;
		while (first < last && space(text[first]))
			++first;
		while (last > first && space(text[last - 1]))
			--last;
		BOOL found = FALSE;
		for (UINT16 index = 0; index < type->count && !found; ++index)
			if (same_name(text + first, last - first, values[index].name)) {
				result |= values[index].value;
				found = TRUE;
			}
		if (!found)
			return E_INVALIDARG;
		start = stop + 1;
	}
	*out = result;
	return S_OK;
}

static HRESULT box_doubles(const IID *reference, const DOUBLE *values, size_t count, IInspectable **out)
{
	return box_struct(reference, values, count * sizeof *values, out);
}

HRESULT convert_text(const WCHAR *type, const WCHAR *given, IInspectable **out)
{
	*out = NULL;
	int length;
	const WCHAR *text = trimmed(given, &length);
	static const WCHAR reference[] = L"Windows.Foundation.IReference`1<";
	const int prefix = ARRAYSIZE(reference) - 1, type_length = lstrlenW(type);
	if (type_length > prefix + 1 && same_text(type, prefix, reference, prefix, FALSE) &&
		type[type_length - 1] == L'>') {
		WCHAR inner[128];
		if (type_length - prefix - 1 >= (int)ARRAYSIZE(inner))
			return missing("XAML conversion to a nested reference");
		memcpy(inner, type + prefix, (type_length - prefix - 1) * sizeof *inner);
		inner[type_length - prefix - 1] = 0;
		return convert_text(inner, given, out);
	}
	if (!lstrcmpW(type, L"String") || !lstrcmpW(type, L"Object")) {
		HSTRING string = NULL;
		HRESULT result = WindowsCreateString(given, (UINT32)lstrlenW(given), &string);
		if (SUCCEEDED(result))
			result = box_string(string, out);
		WindowsDeleteString(string);
		return result;
	}
	if (!lstrcmpW(type, L"Double") || !lstrcmpW(type, L"Single")) {
		DOUBLE value;
		HRESULT result = parse_double(text, length, &value);
		return SUCCEEDED(result) ? box_double(value, out) : result;
	}
	if (!lstrcmpW(type, L"Int32") || !lstrcmpW(type, L"UInt32")) {
		INT64 value;
		BOOL is_signed = type[0] == L'I';
		HRESULT result = parse_integer(text, length, is_signed ? INT32_MIN : 0, is_signed ? INT32_MAX : UINT32_MAX, &value);
		if (FAILED(result))
			return result;
		return is_signed ? box_int32((INT32)value, out) : box_uint32((UINT32)value, out);
	}
	if (!lstrcmpW(type, L"Char16")) {
		if (length != 1)
			return E_INVALIDARG;
		return box_char16(text[0], out);
	}
	if (!lstrcmpW(type, L"Boolean")) {
		if (same_name(text, length, L"True"))
			return box_boolean(TRUE, out);
		if (same_name(text, length, L"False"))
			return box_boolean(FALSE, out);
		return E_INVALIDARG;
	}
	if (!lstrcmpW(type, L"Windows.UI.Xaml.Thickness") || !lstrcmpW(type, L"Windows.UI.Xaml.CornerRadius")) {
		DOUBLE values[4];
		int found;
		BOOL thickness = type[16] == L'T';
		HRESULT result = parse_list(text, length, values, 4, &found);
		if (FAILED(result) || found == 3 || (!thickness && found == 2))
			return E_INVALIDARG;
		if (found == 1)
			values[1] = values[2] = values[3] = values[0];
		else if (found == 2)
			values[2] = values[0], values[3] = values[1];
		return box_doubles(thickness ? &iid_IReference_Thickness : &iid_IReference_CornerRadius, values, 4, out);
	}
	if (!lstrcmpW(type, L"Windows.Foundation.Point") || !lstrcmpW(type, L"Windows.Foundation.Size") ||
		!lstrcmpW(type, L"Windows.Foundation.Rect")) {
		/* These hold Singles. */
		DOUBLE values[4];
		FLOAT singles[4];
		int found, wanted = type[19] == L'R' ? 4 : 2;
		HRESULT result = parse_list(text, length, values, wanted, &found);
		if (FAILED(result) || found != wanted)
			return E_INVALIDARG;
		for (int index = 0; index < wanted; ++index)
			singles[index] = (FLOAT)values[index];
		return box_struct(type[19] == L'R' ? &iid_IReference_Rect : type[19] == L'S' ? &iid_IReference_Size : &iid_IReference_Point, singles,
			wanted * sizeof *singles, out);
	}
	if (!lstrcmpW(type, L"Windows.UI.Xaml.GridLength")) {
		struct {
			DOUBLE value;
			INT32 unit;
		} grid_length = {1, 0};
		if (same_name(text, length, L"Auto"))
			grid_length.unit = 0;
		else if (length && text[length - 1] == L'*') {
			grid_length.unit = 2;
			if (length > 1 && read_number(text, text + length - 1, &grid_length.value) != text + length - 1)
				return E_INVALIDARG;
		} else if (FAILED(parse_double(text, length, &grid_length.value)))
			return E_INVALIDARG;
		else
			grid_length.unit = 1;
		return box_struct(&iid_IReference_GridLength, &grid_length, sizeof grid_length, out);
	}
	if (!lstrcmpW(type, L"Windows.UI.Color") || !lstrcmpW(type, L"Windows.UI.Xaml.Media.Brush")) {
		UINT32 argb;
		if (FAILED(parse_color(text, length, &argb)))
			return E_INVALIDARG;
		if (type[11] == L'X')
			return brush_of_color(argb, out);
		BYTE color[4] = {(BYTE)(argb >> 24), (BYTE)(argb >> 16), (BYTE)(argb >> 8), (BYTE)argb};
		return box_struct(&iid_IReference_Color, color, sizeof color, out);
	}
	if (!lstrcmpW(type, L"Windows.UI.Xaml.Media.FontFamily")) {
		WCHAR name[256];
		if (!length || length >= (int)ARRAYSIZE(name))
			return E_INVALIDARG;
		memcpy(name, text, length * sizeof *name);
		name[length] = 0;
		return font_family_named(name, out);
	}
	if (!lstrcmpW(type, L"Windows.UI.Text.FontWeight")) {
		INT64 number;
		UINT16 weight = 0;
		for (size_t index = 0; index < ARRAYSIZE(font_weights) && !weight; ++index)
			if (same_name(text, length, font_weights[index].name))
				weight = font_weights[index].weight;
		if (!weight && SUCCEEDED(parse_integer(text, length, 1, 999, &number)))
			weight = (UINT16)number;
		return weight ? box_struct(&iid_IReference_FontWeight, &weight, sizeof weight, out) : E_INVALIDARG;
	}
	const struct xaml_enum *enumeration = enum_named(type);
	if (enumeration) {
		INT32 value;
		HRESULT result = parse_enum(enumeration, text, length, &value);
		if (FAILED(result))
			return result;
		return enumeration->flags ? box_uint32((UINT32)value, out) : box_int32(value, out);
	}
	char name[192] = "XAML conversion to ";
	const int start = lstrlenA(name);
	int written = WideCharToMultiByte(CP_UTF8, 0, type, -1, name + start, (int)sizeof name - start - 1, NULL, NULL);
	name[written > 0 ? start + written - 1 : start] = 0;
	return missing(name);
}
