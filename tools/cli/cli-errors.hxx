#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::cli_errors
{
inline constexpr ErrorDefinition USAGE{.code = "cli.usage",
                                       .message =
                                           "Wrong arguments for this command"};

inline constexpr ErrorDefinition UNKNOWN_COMMAND{.code = "cli.unknown-command",
                                                 .message = "Unknown command"};

inline constexpr ErrorDefinition MISSING_FILE{.code = "cli.missing-file",
                                              .message = "File does not exist"};

inline constexpr ErrorDefinition UNREADABLE_FILE{.code = "cli.unreadable-file",
                                                 .message =
                                                     "File cannot be read"};

inline constexpr ErrorDefinition
    NOT_REGULAR_FILE{.code = "cli.not-regular-file",
                     .message = "Path is not a regular file"};

inline constexpr ErrorDefinition
    MANIFEST_TOO_LARGE{.code = "cli.manifest-too-large",
                       .message = "Manifest file is larger than 1 MiB"};

inline constexpr ErrorDefinition
    SOURCE_TOO_LARGE{.code = "cli.source-too-large",
                     .message = "Source file is larger than 4 MiB"};

inline constexpr ErrorDefinition
    TOO_MANY_SOURCES{.code = "cli.too-many-sources",
                     .message = "Project has more source files than the limit "
                                "of 1024"};

inline constexpr ErrorDefinition
    UNREADABLE_DIRECTORY{.code = "cli.unreadable-directory",
                         .message = "Source directory cannot be read"};

inline constexpr ErrorDefinition
    UNWRITABLE_OUTPUT{.code = "cli.unwritable-output",
                      .message = "Output file cannot be written"};

inline constexpr ErrorDefinition
    INVALID_BLOB{.code = "cli.invalid-blob",
                 .message = "Compiled bytecode failed verification, which is a "
                            "compiler bug"};

inline constexpr ErrorDefinition TOML_SYNTAX{.code = "cli.toml-syntax",
                                             .message =
                                                 "Manifest is not valid TOML"};

inline constexpr ErrorDefinition MISSING_KEY{.code = "cli.missing-key",
                                             .message =
                                                 "Required key is missing"};

inline constexpr ErrorDefinition
    UNKNOWN_KEY{.code = "cli.unknown-key",
                .message = "Key is not part of the manifest format"};

inline constexpr ErrorDefinition
    UNKNOWN_TABLE{.code = "cli.unknown-table",
                  .message = "Table is not part of the manifest format"};

inline constexpr ErrorDefinition WRONG_TYPE{.code = "cli.wrong-type",
                                            .message =
                                                "Value has the wrong type"};

inline constexpr ErrorDefinition
    INVALID_VALUE{.code = "cli.invalid-value",
                  .message = "Value is not one of the allowed values"};

inline constexpr ErrorDefinition
    INVALID_ID{.code = "cli.invalid-id",
               .message = "Application id must be reverse-DNS: at least two "
                          "dot-separated segments of lower-case letters and "
                          "digits, each starting with a letter"};

inline constexpr ErrorDefinition
    INVALID_VERSION{.code = "cli.invalid-version",
                    .message = "Version must be MAJOR.MINOR.PATCH with decimal "
                               "numbers and no leading zeros"};

inline constexpr ErrorDefinition
    INVALID_EDITION{.code = "cli.invalid-edition",
                    .message = "Edition must be a four-digit year"};

inline constexpr ErrorDefinition
    INVALID_PLUGIN_NAME{.code = "cli.invalid-plugin-name",
                        .message = "Plugin name must start with a lower-case "
                                   "letter and use only lower-case letters, "
                                   "digits and hyphens"};

inline constexpr ErrorDefinition
    INVALID_IOS_VERSION{.code = "cli.invalid-ios-version",
                        .message = "iOS minimum version must be MAJOR.MINOR or "
                                   "MAJOR.MINOR.PATCH and at least 16.0"};
}
