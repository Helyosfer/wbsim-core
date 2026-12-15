# DRAFT Conan 2 recipe (header-only). Test locally from the repository root:
#   conan create packaging/conan --version 0.2.0
# Before submitting to conan-center-index, switch `export_sources` to a download of the v0.2.0 release archive.
import os

from conan import ConanFile
from conan.tools.files import copy
from conan.tools.layout import basic_layout


class WbsimCoreConan(ConanFile):
    name = "wbsim-core"
    description = "Engine-independent wound ballistics physics core with labelled, sourced parameters"
    license = "MIT"
    url = "https://github.com/Helyosfer/wbsim-core"
    homepage = "https://github.com/Helyosfer/wbsim-core"
    topics = ("wound-ballistics", "physics", "simulation", "forensic-science", "header-only")
    package_type = "header-library"
    settings = "os", "arch", "compiler", "build_type"
    no_copy_source = True

    def export_sources(self):
        root = os.path.join(self.recipe_folder, "..", "..")
        copy(self, "include/*", root, self.export_sources_folder)
        copy(self, "LICENSE", root, self.export_sources_folder)

    def layout(self):
        basic_layout(self, src_folder=".")

    def package_id(self):
        self.info.clear()

    def package(self):
        copy(self, "LICENSE", self.source_folder, os.path.join(self.package_folder, "licenses"))
        copy(self, "*.h", os.path.join(self.source_folder, "include"), os.path.join(self.package_folder, "include"))

    def package_info(self):
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
        self.cpp_info.set_property("cmake_file_name", "wbsim_core")
        self.cpp_info.set_property("cmake_target_name", "wbsim::core")
        self.cpp_info.set_property("pkg_config_name", "wbsim_core")
        if self.settings.os in ("Linux", "FreeBSD"):
            self.cpp_info.system_libs = ["pthread"]
