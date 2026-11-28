// SPDX-License-Identifier: BSD-3-Clause
import QtQuick

// One row of the start page: a gallery page and what it shows.
QtObject {
    required property string title
    required property string description
    required property Component page
}
