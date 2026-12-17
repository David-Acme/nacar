from conan import ConanFile


class FixtureConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")

    def build_requirements(self):
        self.tool_requires("slang/2026.24.1")
