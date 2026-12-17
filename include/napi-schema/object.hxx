#pragma once

#include "schema.hxx"

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace schema {
namespace detail {
inline Napi::Object objectFromValue(
	const Napi::Value &value,
	const ParseContext &context,
	bool coerce,
	bool plainOnly
) {
	if (value.IsUndefined() || value.IsNull())
		failExpected(value, context, "an object");

	if (plainOnly && (value.IsArray() || value.IsFunction()))
		failExpected(value, context, "an object");

	if (coerce)
		return value.ToObject();

	if (!value.IsObject())
		failExpected(value, context, "an object");

	return value.As<Napi::Object>();
}

inline Napi::Array ownEnumerableKeys(const Napi::Object &object) {
	napi_value keys;
	napi_status status = napi_get_all_property_names(
		object.Env(),
		object,
		napi_key_own_only,
		static_cast<napi_key_filter>(napi_key_enumerable | napi_key_skip_symbols),
		napi_key_numbers_to_strings,
		&keys
	);
	NAPI_THROW_IF_FAILED(object.Env(), status, Napi::Array());

	return Napi::Array(object.Env(), keys);
}

inline void validateKnownFields(
	const Napi::Object &object,
	const ParseContext &context,
	const std::set<std::string> &knownFields
) {
	Napi::Array names = object.GetPropertyNames();

	for (std::uint32_t i = 0; i < names.Length(); ++i) {
		std::string name = names.Get(i).ToString().Utf8Value();

		if (!knownFields.contains(name))
			throw Napi::TypeError::New(object.Env(), context.child(name).path + " is not a recognized field");
	}
}

template <auto MemberPointer> struct MemberPointerTraits;

template <typename Owner, typename Member, Member Owner::*MemberPointer> struct MemberPointerTraits<MemberPointer> {
	using owner_type = Owner;
	using member_type = Member;
};
} // namespace detail

class NativeObjectSchema : public Schema<NativeObjectSchema, Napi::Object> {
  public:
	Napi::Object parseValue(const Napi::Value &value, const ParseContext &context) const {
		return detail::objectFromValue(value, context, coerced, plainOnly);
	}

	constexpr NativeObjectSchema coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	constexpr NativeObjectSchema strict() const {
		auto copy = *this;
		copy.plainOnly = true;
		return copy;
	}

	constexpr NativeObjectSchema loose() const {
		auto copy = *this;
		copy.plainOnly = false;
		return copy;
	}

	bool coerced = false;
	bool plainOnly = true;
};

template <typename Owner> class Field {
  public:
	using ApplyFunction = std::function<void(Owner &, const Napi::Object &, const ParseContext &)>;

	Field(std::string name, ApplyFunction apply) : name_(std::move(name)), apply_(std::move(apply)) {
	}

	const std::string &name() const {
		return name_;
	}

	void apply(Owner &owner, const Napi::Object &object, const ParseContext &context) const {
		apply_(owner, object, context);
	}

  private:
	std::string name_;
	ApplyFunction apply_;
};

/**
 * Parses each own enumerable string-keyed property of a plain object with `InnerSchema`.
 */
template <typename InnerSchema>
class RecordSchema
	: public Schema<RecordSchema<InnerSchema>, std::map<std::string, typename InnerSchema::result_type>> {
  public:
	using inner_schema_type = InnerSchema;
	using result_type = std::map<std::string, typename InnerSchema::result_type>;

	explicit constexpr RecordSchema(InnerSchema inner) : inner(std::move(inner)) {
	}

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		Napi::Object object = detail::objectFromValue(value, context, false, true);
		Napi::Array keys = detail::ownEnumerableKeys(object);

		result_type result;

		for (std::uint32_t i = 0; i < keys.Length(); ++i) {
			std::string key = keys.Get(i).As<Napi::String>().Utf8Value();
			result.emplace(key, inner.parseAt(object.Get(key), context.child(key)));
		}

		return result;
	}

	InnerSchema inner;
};

template <typename T> class ObjectSchema : public Schema<ObjectSchema<T>, T> {
  public:
	using result_type = T;

	ObjectSchema() = default;

	ObjectSchema(std::initializer_list<Field<T>> fields) : fields_(fields) {
		for (const auto &field : fields_) {
			if (!knownFields_.insert(field.name()).second)
				throw std::invalid_argument("duplicate schema field: " + field.name());
		}
	}

	T parseValue(const Napi::Value &value, const ParseContext &context) const {
		static_assert(std::is_default_constructible_v<T>, "schema::object<T>() requires T to be default-constructible");

		Napi::Object object = detail::objectFromValue(value, context, coerce_, true);

		if (strict_)
			detail::validateKnownFields(object, context, knownFields_);

		T result{};

		for (const auto &field : fields_)
			field.apply(result, object, context);

		return result;
	}

	ObjectSchema coerce() const {
		auto copy = *this;
		copy.coerce_ = true;
		return copy;
	}

	ObjectSchema strict() const {
		auto copy = *this;
		copy.strict_ = true;
		return copy;
	}

	ObjectSchema loose() const {
		auto copy = *this;
		copy.strict_ = false;
		return copy;
	}

  private:
	std::vector<Field<T>> fields_;
	std::set<std::string> knownFields_;
	bool coerce_ = false;
	bool strict_ = true;
};

template <auto MemberPointer, typename InnerSchema> auto field(std::string name, InnerSchema inner) {
	using Traits = detail::MemberPointerTraits<MemberPointer>;
	using Owner = typename Traits::owner_type;
	using Member = typename Traits::member_type;
	using SchemaT = std::decay_t<InnerSchema>;
	using Parsed = typename SchemaT::result_type;

	static_assert(
		std::is_convertible_v<Parsed, Member> && std::is_assignable_v<Member &, Parsed>,
		"schema::field member type is not assignable from the schema result type"
	);

	auto apply = [name, inner = SchemaT(std::move(inner))](
					 Owner &owner, const Napi::Object &object, const ParseContext &context
				 ) {
		ParseContext fieldContext = context.child(name);
		Napi::Value value = object.Get(name);

		if (value.IsUndefined() && !inner.acceptsMissing())
			detail::fail(object.Env(), fieldContext, "is required");

		owner.*MemberPointer = inner.parseAt(value, fieldContext);
	};

	return Field<Owner>(std::move(name), std::move(apply));
}

template <typename InnerSchema> constexpr RecordSchema<std::decay_t<InnerSchema>> record(InnerSchema inner) {
	return RecordSchema<std::decay_t<InnerSchema>>(std::move(inner));
}

constexpr NativeObjectSchema js_object() {
	return NativeObjectSchema{};
}

template <typename T> ObjectSchema<T> object(std::initializer_list<Field<T>> fields) {
	return ObjectSchema<T>(fields);
}
} // namespace schema
