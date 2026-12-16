from conan import ConanFile


class FixtureConan(ConanFile):
    def requirements(self):
        name = "fmt/12.2.1"
        self.requires(name)
