from conan import ConanFile


class FixtureConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
