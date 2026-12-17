#pragma once

#include "schema.hxx"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace schema {
namespace detail {
/**
 * The largest distance from the epoch a JS `Date` can represent, in milliseconds.
 */
constexpr double maxDateDistance = 8.64e15;

template <std::size_t Size> struct Text {
	char value[Size];

	constexpr bool empty() const {
		return value[0] == '\0';
	}

	std::string string() const {
		return std::string(value);
	}
};

template <std::size_t Size> constexpr Text<Size> text(const char (&value)[Size]) {
	Text<Size> result{};

	for (std::size_t i = 0; i < Size; ++i)
		result.value[i] = value[i];

	return result;
}

inline Napi::Value invoke(
	const Napi::Object &object,
	const char *method,
	const std::initializer_list<napi_value> &arguments
) {
	return object.Get(method).As<Napi::Function>().Call(object, arguments);
}

inline std::int64_t integerProperty(const Napi::Object &object, const char *name) {
	return static_cast<std::int64_t>(object.Get(name).As<Napi::Number>().DoubleValue());
}

inline Napi::Object temporalClass(const Napi::Env &env, std::string_view name) {
	Napi::Value temporal = env.Global().Get("Temporal");

	if (!temporal.IsObject())
		throw Napi::Error::New(env, "Temporal is not available");

	return temporal.As<Napi::Object>().Get(std::string(name)).As<Napi::Object>();
}

/**
 * Combines whole seconds and a same-signed subsecond part into nanoseconds, returning nothing on overflow.
 */
constexpr std::optional<std::int64_t> toNanoseconds(std::int64_t seconds, std::int64_t subsecond) {
	constexpr std::int64_t scale = 1'000'000'000;
	constexpr std::int64_t max = std::numeric_limits<std::int64_t>::max();
	constexpr std::int64_t min = std::numeric_limits<std::int64_t>::min();

	if (seconds > max / scale || seconds < min / scale)
		return std::nullopt;

	std::int64_t scaled = seconds * scale;

	if ((subsecond > 0 && scaled > max - subsecond) || (subsecond < 0 && scaled < min - subsecond))
		return std::nullopt;

	return scaled + subsecond;
}

inline std::int64_t subsecondNanoseconds(const Napi::Object &object) {
	return integerProperty(object, "milliseconds") * 1'000'000 + integerProperty(object, "microseconds") * 1'000 +
		   integerProperty(object, "nanoseconds");
}

inline std::int64_t timeSubsecondNanoseconds(const Napi::Object &object) {
	return integerProperty(object, "millisecond") * 1'000'000 + integerProperty(object, "microsecond") * 1'000 +
		   integerProperty(object, "nanosecond");
}

inline std::int64_t timeSeconds(const Napi::Object &object) {
	return integerProperty(object, "hour") * 3600 + integerProperty(object, "minute") * 60 +
		   integerProperty(object, "second");
}

inline Napi::Object isoCalendar(const Napi::Object &instance) {
	return invoke(instance, "withCalendar", {Napi::String::New(instance.Env(), "iso8601")}).As<Napi::Object>();
}

inline std::chrono::year isoYear(const Napi::Object &iso, const ParseContext &context) {
	std::int64_t year = integerProperty(iso, "year");

	if (year < static_cast<int>(std::chrono::year::min()) || year > static_cast<int>(std::chrono::year::max()))
		fail(iso.Env(), context, "must have a year between -32767 and 32767");

	return std::chrono::year(static_cast<int>(year));
}

inline std::chrono::month isoMonth(const Napi::Object &iso) {
	return std::chrono::month(static_cast<unsigned>(integerProperty(iso, "month")));
}

inline std::chrono::year_month_day isoDate(const Napi::Object &iso, const ParseContext &context) {
	return std::chrono::year_month_day{
		isoYear(iso, context), isoMonth(iso), std::chrono::day(static_cast<unsigned>(integerProperty(iso, "day")))
	};
}

inline std::chrono::nanoseconds epochNanoseconds(const Napi::Object &instance, const ParseContext &context) {
	bool lossless = false;
	std::int64_t nanoseconds = instance.Get("epochNanoseconds").As<Napi::BigInt>().Int64Value(&lossless);

	if (!lossless)
		fail(
			instance.Env(), context, "must be between 1677-09-21T00:12:43.145224192Z and 2262-04-11T23:47:16.854775807Z"
		);

	return std::chrono::nanoseconds(nanoseconds);
}
} // namespace detail

/**
 * Parses a `Date` or a number of milliseconds since the epoch, rejecting invalid dates.
 */
class DateSchema : public Schema<DateSchema, std::chrono::sys_time<std::chrono::milliseconds>> {
  public:
	using result_type = std::chrono::sys_time<std::chrono::milliseconds>;

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		double time = milliseconds(value, context);

		if (!std::isfinite(time) || std::abs(time) > detail::maxDateDistance)
			detail::fail(value.Env(), context, "must be a valid date");

		return result_type(std::chrono::milliseconds(static_cast<std::int64_t>(std::trunc(time))));
	}

	/**
	 * Also accepts any value the `Date` constructor accepts, such as an ISO 8601 string.
	 */
	constexpr DateSchema coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	bool coerced = false;

  private:
	double milliseconds(const Napi::Value &value, const ParseContext &context) const {
		if (value.IsDate())
			return value.As<Napi::Date>().ValueOf();

		if (value.IsNumber())
			return value.As<Napi::Number>().DoubleValue();

		if (!coerced)
			detail::failExpected(value, context, "a date or a number");

		Napi::Function constructor = value.Env().Global().Get("Date").As<Napi::Function>();
		return constructor.New({value}).As<Napi::Date>().ValueOf();
	}
};

/**
 * Kinds of `TemporalSchema`, each naming a Temporal class and converting its instances to a C++ type.
 */
namespace temporal {
struct ZonedTime {
	std::chrono::sys_time<std::chrono::nanoseconds> instant;
	std::chrono::nanoseconds offset;
	std::string timeZone;
};

struct Instant {
	static constexpr std::string_view name = "Instant";
	static constexpr std::string_view expected = "a valid Temporal.Instant or Date";
	static constexpr bool isDuration = false;
	using result_type = std::chrono::sys_time<std::chrono::nanoseconds>;

	static Napi::Value prepare(
		const Napi::Object &temporalClass,
		const Napi::Value &value,
		const ParseContext &context
	) {
		if (!value.IsDate())
			return value;

		double time = value.As<Napi::Date>().ValueOf();

		if (std::isnan(time))
			detail::fail(value.Env(), context, "must be a valid date");

		return detail::invoke(temporalClass, "fromEpochMilliseconds", {Napi::Number::New(value.Env(), time)});
	}

	static result_type convert(const Napi::Object &instance, const ParseContext &context, const Napi::Value &) {
		return result_type(detail::epochNanoseconds(instance, context));
	}
};

struct ZonedDateTime {
	static constexpr std::string_view name = "ZonedDateTime";
	static constexpr std::string_view expected = "a valid Temporal.ZonedDateTime";
	static constexpr bool isDuration = false;
	using result_type = ZonedTime;

	static result_type convert(const Napi::Object &instance, const ParseContext &context, const Napi::Value &) {
		return ZonedTime{
			std::chrono::sys_time<std::chrono::nanoseconds>(detail::epochNanoseconds(instance, context)),
			std::chrono::nanoseconds(detail::integerProperty(instance, "offsetNanoseconds")),
			instance.Get("timeZoneId").As<Napi::String>().Utf8Value()
		};
	}
};

struct PlainDate {
	static constexpr std::string_view name = "PlainDate";
	static constexpr std::string_view expected = "a valid Temporal.PlainDate";
	static constexpr bool isDuration = false;
	using result_type = std::chrono::year_month_day;

	static result_type convert(const Napi::Object &instance, const ParseContext &context, const Napi::Value &) {
		return detail::isoDate(detail::isoCalendar(instance), context);
	}
};

struct PlainDateTime {
	static constexpr std::string_view name = "PlainDateTime";
	static constexpr std::string_view expected = "a valid Temporal.PlainDateTime";
	static constexpr bool isDuration = false;
	using result_type = std::chrono::local_time<std::chrono::nanoseconds>;

	static result_type convert(const Napi::Object &instance, const ParseContext &context, const Napi::Value &) {
		Napi::Object iso = detail::isoCalendar(instance);
		std::int64_t year = detail::integerProperty(iso, "year");
		std::optional<std::int64_t> nanoseconds;

		if (year >= 1677 && year <= 2262) {
			std::chrono::local_days days(detail::isoDate(iso, context));
			std::int64_t seconds = days.time_since_epoch().count() * 86400 + detail::timeSeconds(iso);
			nanoseconds = detail::toNanoseconds(seconds, detail::timeSubsecondNanoseconds(iso));
		}

		if (!nanoseconds)
			detail::fail(
				instance.Env(),
				context,
				"must be between 1677-09-21T00:12:43.145224192 and 2262-04-11T23:47:16.854775807"
			);

		return result_type(std::chrono::nanoseconds(*nanoseconds));
	}
};

struct PlainTime {
	static constexpr std::string_view name = "PlainTime";
	static constexpr std::string_view expected = "a valid Temporal.PlainTime";
	static constexpr bool isDuration = false;
	using result_type = std::chrono::hh_mm_ss<std::chrono::nanoseconds>;

	static result_type convert(const Napi::Object &instance, const ParseContext &, const Napi::Value &) {
		std::int64_t nanoseconds =
			detail::timeSeconds(instance) * 1'000'000'000 + detail::timeSubsecondNanoseconds(instance);
		return result_type(std::chrono::nanoseconds(nanoseconds));
	}
};

struct PlainYearMonth {
	static constexpr std::string_view name = "PlainYearMonth";
	static constexpr std::string_view expected = "a valid Temporal.PlainYearMonth";
	static constexpr bool isDuration = false;
	using result_type = std::chrono::year_month;

	static result_type convert(const Napi::Object &instance, const ParseContext &context, const Napi::Value &) {
		if (instance.Get("calendarId").As<Napi::String>().Utf8Value() != "iso8601")
			detail::fail(instance.Env(), context, "must use the ISO 8601 calendar");

		return std::chrono::year_month{detail::isoYear(instance, context), detail::isoMonth(instance)};
	}
};

struct Duration {
	static constexpr std::string_view name = "Duration";
	static constexpr std::string_view expected = "a valid Temporal.Duration";
	static constexpr bool isDuration = true;
	using result_type = std::chrono::nanoseconds;

	/**
	 * Balances the duration into hours and smaller units, using `relativeTo` from `options` for calendar units.
	 */
	static result_type convert(const Napi::Object &instance, const ParseContext &context, const Napi::Value &options) {
		Napi::Env env = instance.Env();
		Napi::Object rounding = Napi::Object::New(env);
		rounding.Set("largestUnit", "hours");

		if (options.IsObject())
			rounding.Set("relativeTo", options.As<Napi::Object>().Get("relativeTo"));

		Napi::Object balanced;

		try {
			balanced = detail::invoke(instance, "round", {rounding}).As<Napi::Object>();
		} catch (const Napi::Error &) {
			detail::fail(env, context, "must not have years, months or weeks");
		}

		std::int64_t seconds = detail::integerProperty(balanced, "hours") * 3600 +
							   detail::integerProperty(balanced, "minutes") * 60 +
							   detail::integerProperty(balanced, "seconds");

		std::optional<std::int64_t> nanoseconds =
			detail::toNanoseconds(seconds, detail::subsecondNanoseconds(balanced));

		if (!nanoseconds)
			detail::fail(env, context, "must be shorter than 292 years");

		return result_type(*nanoseconds);
	}
};
} // namespace temporal

/**
 * Parses any input the `Kind`'s Temporal class accepts in `from`, checks it against the bounds, then converts it.
 */
template <typename Kind, std::size_t LowerSize = 1, std::size_t UpperSize = 1, std::size_t StartingPointSize = 1>
class TemporalSchema
	: public Schema<TemporalSchema<Kind, LowerSize, UpperSize, StartingPointSize>, typename Kind::result_type> {
	template <typename, std::size_t, std::size_t, std::size_t> friend class TemporalSchema;

  public:
	using result_type = typename Kind::result_type;

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		Napi::Object temporalClass = detail::temporalClass(value.Env(), Kind::name);
		Napi::Value options = compareOptions(value.Env());
		Napi::Object instance = from(temporalClass, value, context);

		checkBounds(temporalClass, instance, options, context);

		return Kind::convert(instance, context, options);
	}

	/**
	 * Requires the input to be equal to or after `value`, or for durations, equal to or longer.
	 */
	template <std::size_t Size> constexpr auto min(const char (&value)[Size]) const {
		return withLower(detail::text(value), true);
	}

	/**
	 * Requires the input to be equal to or before `value`, or for durations, equal to or shorter.
	 */
	template <std::size_t Size> constexpr auto max(const char (&value)[Size]) const {
		return withUpper(detail::text(value), true);
	}

	template <std::size_t Size>
		requires(!Kind::isDuration)
	constexpr auto before(const char (&value)[Size]) const {
		return withUpper(detail::text(value), false);
	}

	template <std::size_t Size>
		requires(!Kind::isDuration)
	constexpr auto after(const char (&value)[Size]) const {
		return withLower(detail::text(value), false);
	}

	template <std::size_t Size>
		requires Kind::isDuration
	constexpr auto lt(const char (&value)[Size]) const {
		return withUpper(detail::text(value), false);
	}

	template <std::size_t Size>
		requires Kind::isDuration
	constexpr auto gt(const char (&value)[Size]) const {
		return withLower(detail::text(value), false);
	}

	template <std::size_t Size> constexpr auto equals(const char (&value)[Size]) const {
		return withLower(detail::text(value), true).withUpper(detail::text(value), true);
	}

	/**
	 * Sets the date durations are measured from, which is required for years, months and weeks.
	 */
	template <std::size_t Size>
		requires Kind::isDuration
	constexpr auto relativeTo(const char (&value)[Size]) const {
		TemporalSchema<Kind, LowerSize, UpperSize, Size> copy{};
		copy.lowerBound = lowerBound;
		copy.upperBound = upperBound;
		copy.lowerInclusive = lowerInclusive;
		copy.upperInclusive = upperInclusive;
		copy.startingPoint = detail::text(value);
		return copy;
	}

	detail::Text<LowerSize> lowerBound{};
	detail::Text<UpperSize> upperBound{};
	detail::Text<StartingPointSize> startingPoint{};
	bool lowerInclusive = true;
	bool upperInclusive = true;

  private:
	template <std::size_t Size>
	constexpr TemporalSchema<Kind, Size, UpperSize, StartingPointSize> withLower(
		const detail::Text<Size> &bound,
		bool inclusive
	) const {
		TemporalSchema<Kind, Size, UpperSize, StartingPointSize> copy{};
		copy.lowerBound = bound;
		copy.upperBound = upperBound;
		copy.startingPoint = startingPoint;
		copy.lowerInclusive = inclusive;
		copy.upperInclusive = upperInclusive;
		return copy;
	}

	template <std::size_t Size>
	constexpr TemporalSchema<Kind, LowerSize, Size, StartingPointSize> withUpper(
		const detail::Text<Size> &bound,
		bool inclusive
	) const {
		TemporalSchema<Kind, LowerSize, Size, StartingPointSize> copy{};
		copy.lowerBound = lowerBound;
		copy.upperBound = bound;
		copy.startingPoint = startingPoint;
		copy.lowerInclusive = lowerInclusive;
		copy.upperInclusive = inclusive;
		return copy;
	}

	Napi::Value compareOptions(const Napi::Env &env) const {
		if (startingPoint.empty())
			return env.Undefined();

		Napi::Object options = Napi::Object::New(env);
		options.Set("relativeTo", startingPoint.string());
		return options;
	}

	Napi::Object from(const Napi::Object &temporalClass, const Napi::Value &value, const ParseContext &context) const {
		Napi::Value input = value;

		if constexpr (requires { Kind::prepare(temporalClass, value, context); })
			input = Kind::prepare(temporalClass, value, context);

		try {
			return detail::invoke(temporalClass, "from", {input}).As<Napi::Object>();
		} catch (const Napi::Error &) {
			detail::failExpected(value, context, Kind::expected);
		}
	}

	/**
	 * Compares `instance` with `bound`, throwing a `RangeError` if `bound` itself can't be compared.
	 */
	int compare(
		const Napi::Object &temporalClass,
		const Napi::Object &instance,
		const std::string &bound,
		const Napi::Value &options,
		const ParseContext &context
	) const {
		Napi::Env env = instance.Env();
		Napi::String boundValue = Napi::String::New(env, bound);

		try {
			return detail::invoke(temporalClass, "compare", {instance, boundValue, options})
				.As<Napi::Number>()
				.Int32Value();
		} catch (const Napi::Error &) {
		}

		try {
			detail::invoke(temporalClass, "compare", {boundValue, boundValue, options});
		} catch (const Napi::Error &) {
			throw Napi::RangeError::New(env, "Can't compare " + std::string(Kind::name) + " values with " + bound);
		}

		detail::fail(env, context, "could not be compared with " + bound);
	}

	void checkBounds(
		const Napi::Object &temporalClass,
		const Napi::Object &instance,
		const Napi::Value &options,
		const ParseContext &context
	) const {
		if (!lowerBound.empty()) {
			int order = compare(temporalClass, instance, lowerBound.string(), options, context);

			if (order < 0 || (order == 0 && !lowerInclusive))
				failBound(instance, context, lowerDescription());
		}

		if (!upperBound.empty()) {
			int order = compare(temporalClass, instance, upperBound.string(), options, context);

			if (order > 0 || (order == 0 && !upperInclusive))
				failBound(instance, context, upperDescription());
		}
	}

	std::string lowerDescription() const {
		if (lowerInclusive && upperInclusive && lowerBound.string() == upperBound.string())
			return "equal to " + lowerBound.string();

		if constexpr (Kind::isDuration)
			return (lowerInclusive ? "at least " : "longer than ") + lowerBound.string();
		else
			return (lowerInclusive ? "at or after " : "after ") + lowerBound.string();
	}

	std::string upperDescription() const {
		if (lowerInclusive && upperInclusive && lowerBound.string() == upperBound.string())
			return "equal to " + upperBound.string();

		if constexpr (Kind::isDuration)
			return (upperInclusive ? "at most " : "shorter than ") + upperBound.string();
		else
			return (upperInclusive ? "at or before " : "before ") + upperBound.string();
	}

	[[noreturn]] static void failBound(
		const Napi::Object &instance,
		const ParseContext &context,
		const std::string &description
	) {
		detail::fail(instance.Env(), context, "must be " + description + ", got " + instance.ToString().Utf8Value());
	}
};

constexpr DateSchema date() {
	return DateSchema{};
}

constexpr TemporalSchema<temporal::Instant> instant() {
	return {};
}

constexpr TemporalSchema<temporal::ZonedDateTime> zonedDateTime() {
	return {};
}

constexpr TemporalSchema<temporal::PlainDate> plainDate() {
	return {};
}

constexpr TemporalSchema<temporal::PlainDateTime> plainDateTime() {
	return {};
}

constexpr TemporalSchema<temporal::PlainTime> plainTime() {
	return {};
}

constexpr TemporalSchema<temporal::PlainYearMonth> plainYearMonth() {
	return {};
}

constexpr TemporalSchema<temporal::Duration> duration() {
	return {};
}
} // namespace schema
