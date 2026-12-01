#include <cxxtest/TestSuite.h>

#include "backends/platform/dos/dos-drives.h"

/**
 * The drives the file browser lists above C:\ on DOS: letters DOS does not have are left out, a floppy drive's
 * second letter (B: on a machine with one floppy drive) is never used, and only drives that can be empty have
 * their disk looked at. See dos-drives.h.
 */
class DosDrivesTestSuite : public CxxTest::TestSuite {
public:
	void test_letters_dos_does_not_have_are_hidden() {
		DosDriveInfo missing;
		TS_ASSERT_EQUALS(dosDriveListing(5, missing), kDosDriveHidden);
		missing.removable = true;
		TS_ASSERT_EQUALS(dosDriveListing(1, missing), kDosDriveHidden);
	}

	void test_hard_disks_are_listed_without_reading_them() {
		DosDriveInfo hardDisk;
		hardDisk.exists = true;
		TS_ASSERT_EQUALS(dosDriveListing(3, hardDisk), kDosDriveListed);
		TS_ASSERT(!dosDriveNeedsLetter(3, hardDisk));
	}

	void test_drives_that_can_be_empty_are_listed_if_ready() {
		DosDriveInfo floppy;
		floppy.exists = true;
		floppy.removable = true;
		TS_ASSERT_EQUALS(dosDriveListing(1, floppy), kDosDriveIfReady);

		DosDriveInfo cdRom;
		cdRom.exists = true;
		cdRom.remote = true;
		TS_ASSERT_EQUALS(dosDriveListing(4, cdRom), kDosDriveIfReady);
	}

	void test_one_floppy_drive_is_listed_once() {
		// One floppy drive is A: and B:; DOS is using A:
		DosDriveInfo letterA;
		letterA.exists = true;
		letterA.removable = true;
		letterA.activeLetter = 1;
		DosDriveInfo letterB = letterA;
		TS_ASSERT_EQUALS(dosDriveListing(1, letterA), kDosDriveIfReady);
		TS_ASSERT(!dosDriveNeedsLetter(1, letterA));
		TS_ASSERT_EQUALS(dosDriveListing(2, letterB), kDosDriveHidden);
	}

	void test_a_floppy_drive_used_as_b_is_listed_as_a() {
		// DOS was last told to use B:: A: is listed, after DOS is told to use A: again, and B: is not
		DosDriveInfo letterA;
		letterA.exists = true;
		letterA.removable = true;
		letterA.activeLetter = 2;
		TS_ASSERT_EQUALS(dosDriveListing(1, letterA), kDosDriveIfReady);
		TS_ASSERT(dosDriveNeedsLetter(1, letterA));

		DosDriveInfo letterB = letterA;
		letterB.activeLetter = 1;  // as it is once A: was read
		TS_ASSERT_EQUALS(dosDriveListing(2, letterB), kDosDriveHidden);
	}

	void test_two_floppy_drives_are_both_listed() {
		DosDriveInfo floppy;
		floppy.exists = true;
		floppy.removable = true;
		TS_ASSERT_EQUALS(dosDriveListing(1, floppy), kDosDriveIfReady);
		TS_ASSERT_EQUALS(dosDriveListing(2, floppy), kDosDriveIfReady);
	}

	void test_drive_roots() {
		TS_ASSERT_EQUALS(dosDriveRoot(1), "A:/");
		TS_ASSERT_EQUALS(dosDriveRoot(3), "C:/");
		TS_ASSERT_EQUALS(dosDriveRoot(26), "Z:/");
	}
};
