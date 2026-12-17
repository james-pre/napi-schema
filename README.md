# napi-schema

Header-only schemas for validating and converting JavaScript values into C++ types with [node-addon-api](https://github.com/nodejs/node-addon-api).

Requires C++20 and node-addon-api's C++ exceptions (`NODE_ADDON_API_CPP_EXCEPTIONS`).

## Installation

Add the repository as a submodule:

```sh
git submodule add https://github.com/james-pre/napi-schema deps/napi-schema
```

Then link the interface target from your `CMakeLists.txt`:

```cmake
add_subdirectory(deps/napi-schema)
target_link_libraries(${PROJECT_NAME} PRIVATE napi-schema)
```

## Usage

```cpp
#include <napi-schema.hxx>

struct DuckOptions
{
	bool canQuack;
	std::optional<double> waddleSpeed;
	std::variant<std::string, std::vector<std::string>> name;
};

static const auto DuckOptionsSchema = schema::object<DuckOptions>({
	schema::field<&DuckOptions::canQuack>("canQuack", schema::boolean().defaultTo(false)),
	schema::field<&DuckOptions::waddleSpeed>("waddleSpeed", schema::number().optional()),
	schema::field<&DuckOptions::name>("name", schema::variant(schema::string(), schema::array(schema::string()))),
});

Napi::Value Clone(const Napi::CallbackInfo &args)
{
	DuckOptions options = DuckOptionsSchema.parse(args[1]);
	// ...
}
```

Each schema type also has its own header under `napi-schema/`, such as `<napi-schema/object.hxx>`.

Parse errors are thrown as a JS `TypeError` naming the path of the offending value, such as `$.waddleSpeed must be a number, got string`.

## Schemas

| Schema | Result | Accepts |
| --- | --- | --- |
| `boolean()` | `bool` | a boolean |
| `string()` | `std::string` | a string |
| `number()` | `double` | a number |
| `integer<T>()` | `T`, default `std::int64_t` | an integer number within `.min()` and `.max()` |
| `bigint()` | `std::uint64_t` | a bigint |
| `date()` | `std::chrono::sys_time<std::chrono::milliseconds>` | a valid `Date` or number of milliseconds |
| `instant()`, `plainDate()`, ... | `std::chrono` types | Temporal values, see [Temporal](#temporal) |
| `enumeration(choice("name", value), ...)` | the values' type, or `T` with `enumeration<T>` | one of the names |
| `function()` | `Napi::Function` | a function |
| `js_object()` | `Napi::Object` | an object |
| `js_value()` | `Napi::Value` | anything |
| `array(schema)` | `std::vector` | an array |
| `record(schema)` | `std::map<std::string, T>` | an object, parsing each own enumerable property |
| `variant(schemas...)` | `std::variant` | a value matching any of the schemas, tried in order |
| `object<T>({fields...})` | `T` | an object with the fields |
| `lazy(getter)` | the getter's schema's result | what the getter's schema accepts, for recursive schemas |

`.optional()` and `.defaultTo(value)` accept `undefined` and `null`. `.coerce()` converts values using JS conversions where supported.

```cpp
schema::enumeration(schema::choice("soft", GIT_RESET_SOFT), schema::choice("mixed", GIT_RESET_MIXED))
// $ must be one of 'soft', 'mixed', got 'keep'

schema::integer<unsigned>().max(100)
// $ must be an integer between 0 and 100, got 1.5
```

Positional arguments are parsed with `schema::argument`, which reports errors under the given name:

```cpp
std::string spec = schema::argument(info, 0, "spec", schema::string());
std::string target = schema::argument(info, 1, "target", schema::string().defaultTo("HEAD"));
// spec must be a string, got number
```

Custom schemas derive from `schema::Schema<Derived, Result>`, define `parseValue`, and report errors with `schema::fail` and `schema::failExpected`:

```cpp
class ObjectIdSchema : public schema::Schema<ObjectIdSchema, git_oid>
{
public:
	git_oid parseValue(const Napi::Value &value, const schema::ParseContext &context) const
	{
		if (!value.IsString())
			schema::failExpected(value, context, "an object id");
		// $.target must be an object id, got number

		git_oid id;
		if (git_oid_fromstr(&id, value.As<Napi::String>().Utf8Value().c_str()) != 0)
			schema::fail(value.Env(), context, "must be a full object id");
		// $.target must be a full object id

		return id;
	}
};
```

## Temporal

Temporal schemas parse anything the Temporal class's `from` accepts, such as RFC 9557 strings, Temporal objects and property bags, then convert it to a `std::chrono` type. Dates in other calendars are converted to the ISO 8601 calendar.

| Schema | Result |
| --- | --- |
| `instant()` | `std::chrono::sys_time<std::chrono::nanoseconds>`, also accepting a `Date` |
| `zonedDateTime()` | `schema::temporal::ZonedTime`, with the instant, UTC offset and time zone |
| `plainDate()` | `std::chrono::year_month_day` |
| `plainDateTime()` | `std::chrono::local_time<std::chrono::nanoseconds>` |
| `plainTime()` | `std::chrono::hh_mm_ss<std::chrono::nanoseconds>` |
| `plainYearMonth()` | `std::chrono::year_month`, in the ISO 8601 calendar only |
| `duration()` | `std::chrono::nanoseconds` |

Values outside what the result type can hold are rejected, such as instants outside 1677 to 2262.

Each schema has `min`, `max`, `before`, `after` and `equals` checks, compared with the Temporal class's `compare`. `duration()` has `lt` and `gt` in place of `before` and `after`. Durations with years, months or weeks need a starting point to compare or convert:

```cpp
schema::plainDate().min("2026-01-01").before("2027-01-01")
// $ must be at or after 2026-01-01, got 2025-12-31

schema::duration().relativeTo("2026-01-01").max("P1M")
```

Temporal is available globally in Node.js 26 and later. In other runtimes, load a polyfill before parsing.

## Annotations

With C++26 reflection (GCC 16 with `-std=c++26 -freflection`), schemas can be declared as annotations on the struct itself:

```cpp
struct [[=schema::object().loose()]] DuckOptions
{
	[[=schema::boolean().defaultTo(false)]] bool canQuack;
	[[=schema::number().optional()]] std::optional<double> waddleSpeed;
	[[=schema::variant(schema::string(), schema::array(schema::string()))]] std::variant<std::string, std::vector<std::string>> name;
	[[=schema::string()]] std::string cmp = "eq";
	[[=schema::array(schema::object<DuckOptions>()).optional()]] std::optional<std::vector<DuckOptions>> ducklings;
};

DuckOptions options = schema::parse<DuckOptions>(args[1]);
```

Only annotated members are parsed, using the member's name as the key. A missing value keeps the member's default member initializer if it has one. The struct annotation is optional and sets the defaults for `schema::object<T>()`, which can be overridden with `.coerce()`, `.strict()` and `.loose()`.

Annotation values must be structural types, so `defaultTo` only works with values such as numbers and booleans; use a default member initializer for strings and containers.

Errors from `schema::parse<T>` and `schema::object<T>().parse` start with the struct's name instead of `$`, such as `DuckOptions.waddleSpeed must be a number, got string`.

`.orEmpty()`, on `schema::object<T>()` or the struct annotation, parses `undefined` and `null` as an empty object so the member defaults still apply, which suits optional options arguments:

```cpp
struct [[=schema::object().orEmpty()]] LogOptions
{
	[[=schema::boolean().defaultTo(true)]] bool decorate;
};

LogOptions options = schema::argument(info, 1, schema::object<LogOptions>());
```
