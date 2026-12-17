#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::vm_errors
{
inline constexpr ErrorDefinition
    BLOB_TOO_LARGE{.code = "vm.blob-too-large",
                   .message = "The blob is larger than the bytecode format "
                              "allows"};

inline constexpr ErrorDefinition
    TRUNCATED_BLOB{.code = "vm.truncated-blob",
                   .message = "The blob ends before its header says it does"};

inline constexpr ErrorDefinition
    BAD_MAGIC{.code = "vm.bad-magic",
              .message = "The blob does not start with the nacar magic"};

inline constexpr ErrorDefinition
    BAD_VERSION{.code = "vm.bad-version",
                .message = "The blob version is not one this runtime reads"};

inline constexpr ErrorDefinition
    BAD_SECTION_TABLE{.code = "vm.bad-section-table",
                      .message = "The section table does not list the six "
                                 "sections in their fixed order"};

inline constexpr ErrorDefinition
    TRUNCATED_SECTION{.code = "vm.truncated-section",
                      .message = "A section lies outside the blob"};

inline constexpr ErrorDefinition
    BAD_SECTION_SIZE{.code = "vm.bad-section-size",
                     .message = "A section size is not a whole number of "
                                "entries"};

inline constexpr ErrorDefinition
    TOO_MANY_SLOTS{.code = "vm.too-many-slots",
                   .message = "The program has more slots than the bytecode "
                              "format allows"};

inline constexpr ErrorDefinition
    TOO_MANY_CONSTANTS{.code = "vm.too-many-constants",
                       .message = "The program has more constants than the "
                                  "bytecode format allows"};

inline constexpr ErrorDefinition
    TOO_MANY_STRING_BYTES{.code = "vm.too-many-string-bytes",
                          .message = "The program has more string bytes than "
                                     "the bytecode format allows"};

inline constexpr ErrorDefinition
    TOO_MANY_INSTRUCTIONS{.code = "vm.too-many-instructions",
                          .message = "The program has more instructions than "
                                     "the bytecode format allows"};

inline constexpr ErrorDefinition
    TOO_MANY_BINDINGS{.code = "vm.too-many-bindings",
                      .message = "The program has more bindings than the "
                                 "bytecode format allows"};

inline constexpr ErrorDefinition
    TOO_MANY_DEPENDENCIES{.code = "vm.too-many-dependencies",
                          .message = "The program has more dependencies than "
                                     "the bytecode format allows"};

inline constexpr ErrorDefinition
    BAD_TYPE_TAG{.code = "vm.bad-type-tag",
                 .message = "A value type tag is not one the format defines"};

inline constexpr ErrorDefinition
    BAD_CONSTANT{.code = "vm.bad-constant",
                 .message = "A constant does not hold the payload its kind "
                            "requires"};

inline constexpr ErrorDefinition
    BAD_OPCODE{.code = "vm.bad-opcode",
               .message = "An instruction has an opcode the format does not "
                          "define"};

inline constexpr ErrorDefinition
    BAD_INDEX{.code = "vm.bad-index",
              .message = "An index points outside its table, or a slot that "
                         "is not a storage group representative"};

inline constexpr ErrorDefinition
    BAD_JUMP{.code = "vm.bad-jump",
             .message = "A jump is not aligned to an instruction, points "
                        "backwards or leaves its program, or reaches an "
                        "instruction that no path leads to"};

inline constexpr ErrorDefinition
    STACK_UNDERFLOW{.code = "vm.stack-underflow",
                    .message = "An instruction pops more values than the "
                               "stack holds"};

inline constexpr ErrorDefinition
    STACK_OVERFLOW{.code = "vm.stack-overflow",
                   .message = "A program needs more stack than the stack depth "
                              "limit allows"};

inline constexpr ErrorDefinition
    STACK_RESIDUE{.code = "vm.stack-residue",
                  .message = "A program does not leave exactly one value, or "
                             "two paths reach a jump target with different "
                             "stacks"};

inline constexpr ErrorDefinition
    TYPE_MISMATCH{.code = "vm.type-mismatch",
                  .message = "A value has the wrong type for its instruction "
                             "or its slot"};

inline constexpr ErrorDefinition
    DUPLICATE_WRITER{.code = "vm.duplicate-writer",
                     .message = "Two bindings write one storage group"};

inline constexpr ErrorDefinition
    BINDING_CYCLE{.code = "vm.binding-cycle",
                  .message = "The bindings read each other in a cycle, "
                             "expected each binding to depend only on "
                             "bindings that do not depend on it"};

inline constexpr ErrorDefinition
    UNKNOWN_SLOT{.code = "vm.unknown-slot",
                 .message = "Unknown slot, expected a slot of the loaded "
                            "program"};

inline constexpr ErrorDefinition
    NOT_A_SOURCE{.code = "vm.not-a-source",
                 .message = "Not a source, expected a slot that no binding "
                            "writes"};

inline constexpr ErrorDefinition
    TOO_MANY_ELEMENTS{.code = "vm.too-many-elements",
                      .message = "The program has more elements than the "
                                 "bytecode format allows"};

inline constexpr ErrorDefinition
    BAD_ELEMENT_KIND{.code = "vm.bad-element-kind",
                     .message = "An element names a catalog kind that does "
                                "not exist"};

inline constexpr ErrorDefinition
    BAD_ELEMENT_ROLE{.code = "vm.bad-element-role",
                     .message = "An element's role is not visual or state, or "
                                "a state has a catalog kind or a child"};

inline constexpr ErrorDefinition
    BAD_ELEMENT_MASK{.code = "vm.bad-element-mask",
                     .message = "An element's explicit mask names a property "
                                "that the element does not have"};

inline constexpr ErrorDefinition
    BAD_ELEMENT_TREE{.code = "vm.bad-element-tree",
                     .message = "The elements are not a pre-order forest of "
                                "components with catalog elements below them"};

inline constexpr ErrorDefinition
    BAD_ELEMENT_SLOTS{.code = "vm.bad-element-slots",
                      .message = "An element's slots do not match its kind, "
                                 "or the slot ranges are not in order"};
}
