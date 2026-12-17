#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::check_errors
{
inline constexpr ErrorDefinition
    UNKNOWN_NAME{.code = "check.unknown-name",
                 .message = "Name is not an id, a property or an imported "
                            "component in this scope"};

inline constexpr ErrorDefinition
    UNKNOWN_PROPERTY{.code = "check.unknown-property",
                     .message = "Element or value has no property with this "
                                "name"};

inline constexpr ErrorDefinition
    UNKNOWN_ELEMENT_TYPE{.code = "check.unknown-element-type",
                         .message = "Element type is not a built-in element, "
                                    "a component of this file or an import"};

inline constexpr ErrorDefinition
    UNKNOWN_TYPE{.code = "check.unknown-type",
                 .message = "Type name is not a built-in type, a component "
                            "of this file or an import"};

inline constexpr ErrorDefinition
    UNKNOWN_SIGNAL{.code = "check.unknown-signal",
                   .message = "Handler names no signal of this element"};

inline constexpr ErrorDefinition
    UNKNOWN_UNIT{.code = "check.unknown-unit",
                 .message = "Number unit is not dp, ms or s"};

inline constexpr ErrorDefinition
    MISSING_UNIT{.code = "check.missing-unit",
                 .message = "Number has no unit; only a bare 0 may omit it"};

inline constexpr ErrorDefinition
    NUMBER_NOT_REPRESENTABLE{.code = "check.number-not-representable",
                             .message = "Number overflows or has more "
                                        "digits than its unit holds"};

inline constexpr ErrorDefinition
    DUPLICATE_DECLARATION{.code = "check.duplicate-declaration",
                          .message = "Name is already declared in this scope"};

inline constexpr ErrorDefinition
    DUPLICATE_ID{.code = "check.duplicate-id",
                 .message = "Id is already used in this component"};

inline constexpr ErrorDefinition
    DUPLICATE_BINDING{.code = "check.duplicate-binding",
                      .message = "Property or signal is bound more than once"};

inline constexpr ErrorDefinition
    TYPE_MISMATCH{.code = "check.type-mismatch",
                  .message = "Value or operand has a type that does not fit "
                             "here"};

inline constexpr ErrorDefinition
    COLOR_NOT_HEX{.code = "check.color-not-hex",
                  .message = "A colour literal has a character after the # "
                             "that is not a hexadecimal digit"};

inline constexpr ErrorDefinition
    COLOR_DIGIT_COUNT{.code = "check.color-digit-count",
                      .message = "A colour literal needs 3, 4, 6 or 8 "
                                 "hexadecimal digits after the #"};

inline constexpr ErrorDefinition
    MIXED_UNITS{.code = "check.mixed-units",
                .message = "Length and duration cannot be combined"};

inline constexpr ErrorDefinition
    ARGUMENT_COUNT{.code = "check.argument-count",
                   .message = "Call passes a different number of arguments "
                              "than the callback declares"};

inline constexpr ErrorDefinition
    WRITE_OUT_PROPERTY{.code = "check.write-out-property",
                       .message = "An out property is written from outside "
                                  "its component"};

inline constexpr ErrorDefinition
    WRITE_IN_PROPERTY{.code = "check.write-in-property",
                      .message = "An in property is written from inside its "
                                 "component"};

inline constexpr ErrorDefinition
    NOT_ACCESSIBLE{.code = "check.not-accessible",
                   .message = "A private property or a property without a "
                              "qualifier is used from outside its component"};

inline constexpr ErrorDefinition
    NOT_A_VALUE{.code = "check.not-a-value",
                .message = "Element or component name is not a value"};

inline constexpr ErrorDefinition
    NOT_CALLABLE{.code = "check.not-callable",
                 .message = "Only a callback call may be a handler, and only "
                            "a callback of this component may be called"};

inline constexpr ErrorDefinition
    MISPLACED_MEMBER{.code = "check.misplaced-member",
                     .message = "Member is not allowed in this body"};

inline constexpr ErrorDefinition
    UNSUPPORTED_CONSTRUCT{.code = "check.unsupported-construct",
                          .message = "Construct is parsed but not checked yet"};

inline constexpr ErrorDefinition
    BINDING_CYCLE{.code = "check.binding-cycle",
                  .message = "Binding reads a property that depends on this "
                             "binding"};

inline constexpr ErrorDefinition
    TWO_WAY_TYPE_MISMATCH{.code = "check.two-way-type-mismatch",
                          .message = "Both sides of a two-way binding must "
                                     "have the same type"};

inline constexpr ErrorDefinition
    UNSET_GEOMETRY_READ{.code = "check.unset-geometry-read",
                        .message = "Binding reads x, y, width, height or "
                                   "inset of an element that the program "
                                   "does not set"};

inline constexpr ErrorDefinition
    TOO_MANY_COMPONENTS{.code = "check.too-many-components",
                        .message = "File declares more components than the "
                                   "checker limit"};

inline constexpr ErrorDefinition
    TOO_MANY_ELEMENTS{.code = "check.too-many-elements",
                      .message = "File has more elements than the checker "
                                 "limit"};

inline constexpr ErrorDefinition
    TOO_MANY_SLOTS{.code = "check.too-many-slots",
                   .message = "Element properties exceed the checker limit"};

inline constexpr ErrorDefinition
    TOO_MANY_BINDINGS{.code = "check.too-many-bindings",
                      .message = "File has more bindings than the checker "
                                 "limit"};

inline constexpr ErrorDefinition
    TOO_MANY_DEPENDENCIES{.code = "check.too-many-dependencies",
                          .message = "Dependency sets exceed the checker "
                                     "limit"};
}
