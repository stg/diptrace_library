"""Acceptance rules for differences observed at format boundaries."""
from collections import ChainMap, Counter, defaultdict
from decimal import Decimal, ROUND_HALF_EVEN
from fractions import Fraction
from functools import cache, partial
from heapq import nlargest, nsmallest
from io import BytesIO
from itertools import chain
import math
import re
from xml.etree import ElementTree as ET

from diptracelib import UnresolvedReference, _diptrace_native, pattern_bounds
from diptracelib.common import asc, xml
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT, UNIT_NAMES
from diptracelib.common.numbers import decimal_scale
from diptracelib.common.source_tree import SourceElement
from diptracelib.common.text.windows_1252 import project as windows_1252_text
from diptracelib.source_syntax import load_text_source

from .asc_frames import _named_number as _asc_named_number, _number as _asc_positional_number
from .asc_frames import _footprint_coordinates, active_pad_rows, asc_flat_shapes, shared_decode_shift
from .asc_frames import asc_scalar as _asc_scalar


_PATTERN_DEFAULT = re.compile(r'/Library\[1\]/Patterns\[1\]/Pattern\[[1-9][0-9]*\]/Value')
_EMPTY_TEXT = ('text', '', '')
_NO_REFERENCE = ('null', '', None)
ELIXML_UNASSIGNED_PAD_RULE = 'component-elixml-unassigned-pad-key'
_ACTIVE_PAGE = '/Schematic[1]/ActivePage'
_FIRST_PAGE = '/Schematic[1]/Pages[1]/Page[1]'
SCHEMATIC_XML_ACTIVE_VIEWPORT = 'schematic-xml-active-viewport'
_SCHEMATIC_NET_PATH = re.compile(r'/Schematic\[1\]/Nets\[1\]/Net\[([1-9]\d*)\]')
NET_ID_OMISSION_NOTICES = {
    ('schematic', 'asc'): 'net-hidden-id',
    ('schematic', 'dch'): 'net-hidden-id',
    ('schematic', 'dchxml'): 'net-hidden-id',
    ('pcb', 'asc'): 'net-update-key',
    ('pcb', 'dip'): 'persistent-net-id',
    ('pcb', 'dipxml'): 'persistent-net-id',
}
_CACHE_SLOTS = '/Schematic/CacheLib/Slots/Slot'
_COMPONENT_STYLES = '/Schematic/CacheLib/ComponentStyles/Slot'
_ACTIVE_CACHE = '/Schematic/DesignCache_Links/Link'
_PLACEMENTS = '/Schematic/Components/Part'
SCHEMATIC_RESOURCE_OMISSIONS = {
    'supplemental-component-styles': (('ComponentStyles', 'Slots', 'Slot', 'LibrarySlot'),),
    'standalone-library-resources': (('Patterns', 'Patterns', 'Pattern', 'Pattern'),
                                    ('PadStyles', 'PadStyles', 'PadStyle', 'PadStyle')),
    'unused-pattern-catalog': (('PatternCategories', 'Categories', 'Category', 'CatalogCategory'),),
}
_PLACEMENT_FIELDS = ('Name', 'Value', 'Category', 'AddFields')
_PLACEMENT_ANGLE = re.compile(r'(?P<owner>/Schematic\[1\]/Components\[1\]/Part\[[1-9]\d*\])/Angle')
_DCH_QUARTER_TURNS = {round(math.degrees(round(math.radians(angle), 4)), 4): angle
                      for angle in (90., 180., 270.)}
_PLACEMENT_ANGLE_RULE = 'schematic-placement-angle-grid'
ACTIVE_ROUTE_SELECTION = 'active-route-selection'
SCHEMATIC_XML_BASE_NAME = 'schematic-xml-placed-name-default'
_PLACED_PIN_LENGTH = re.compile(
    r'(?P<part>/Schematic\[1\]/Components\[1\]/Part\[\d+\])/Pins\[1\]/Pin\[\d+\]/Length')
_CATEGORY_INDEX_TAGS = ('Category', 'Type', 'SubType')
_DATASHEET_STYLE_RULE = 'older-dchxml-placement-datasheet-style'
SCHEMATIC_ASC_CACHED_DATASHEET = 'cached-symbol-datasheet'
SCHEMATIC_ASC_TITLE_BLOCKS_NOTICE = 'page-title-blocks'
SCHEMATIC_SUPPLIER_DEFAULT = 'supplier-preference-default'
SUPPLIER_PREFERENCE = 'supplier-preference'
_SCHEMATIC_MAIN_SUPPLIER = re.compile(
    r'(?P<part>/Schematic\[1\]/Components\[1\]/Part\[\d+\])/Suppliers\[1\]/MainSupplier')
_SCHEMATIC_TITLE_BLOCK = re.compile(
    r'(?P<slot>(?P<page>/Schematic\[1\]/Pages\[1\]/Page\[\d+\])/TitleBlocks\[1\]/TitleBlock\[\d+\])(?=/|$)')
_ASC_QUOTED_TEXT = str.maketrans('"\r\n', '!!!')
_DCHXML_PAD_KEY = 'dchxml-positional-pad-key'
_SYMBOL_PAD = re.compile(
    r'(?P<table>/Schematic\[1\]/(?:Components\[1\]/Part\[\d+\]|'
    r'CacheLib\[1\]/(?:Slots|ComponentStyles)\[1\]/Slot\[\d+\]/Definition\[\d+\])/Pattern\[1\]/Pads\[1\])'
    r'/Pad\[\d+\](?P<field>/.*)?$'
)
_DCHXML_PLACEMENT_OWNER = r'/Schematic\[1\]/Components\[1\]/Part\[\d+\]'
_DCHXML_PLACED_PATTERN = rf'(?P<placement>{_DCHXML_PLACEMENT_OWNER})/Pattern\[1\]'
SCHEMATIC_FOOTPRINT_VERTEX = re.compile(
    r'Shapes\[1\]/Shape\[(?P<shape>[1-9]\d*)\]/Points_New\[1\]/pt\[(?P<point>[1-9]\d*)\]/(?P<axis>[XY])'
)
_DCHXML_PLACED_PAD_SUFFIX = r'/Pads\[1\]/Pad\[(?P<pad>[1-9]\d*)\]'
_DCHXML_PLACED_PAD = '(?P<owner>' + _DCHXML_PLACED_PATTERN + _DCHXML_PLACED_PAD_SUFFIX + ')'
_DCHXML_PLACED_PAD_PATH = re.compile(_DCHXML_PLACED_PAD)
_DCHXML_PLACED_CONTOUR = re.compile(_DCHXML_PLACED_PAD + r'/PadPoints_New\[1\]/')
_DCHXML_CACHED_OWNER = (
    r'/Schematic\[1\]/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>[1-9]\d*)\]/Definition\[(?P<variant>[1-9]\d*)\]'
)
CACHED_PIN_DELAY = 'cached-pin-delay'
PCB_ASC_CACHED_PIN_OPTIONS = 'cached-pin-options'
PCB_XML_CACHED_PIN_DELAY_DEFAULT = 'pcb-xml-cached-pin-delay-default'
_SCHEMATIC_ZERO_CACHED_PIN_DELAY = 'schematic-zero-cached-pin-delay'
_SCHEMATIC_CACHED_DELAY = re.compile(
    rf'(?P<part>{_DCHXML_CACHED_OWNER}/Part\[1\])/Pins\[1\]/Pin\[[1-9]\d*\]/SignalDelay')
_SCHEMATIC_CACHED_FOLDER = re.compile(
    r'(?P<part>/Schematic\[1\]/CacheLib\[1\]/(?P<table>Slots|ComponentStyles)\[1\]/'
    r'Slot\[(?P<slot>[1-9]\d*)\]/Definition\[(?P<unit>[1-9]\d*)\]/Part\[1\])/SubfolderIndex')
SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX = 'schematic-xml-empty-subfolder-index'
_CACHED_PART_IDENTITY = ('@record', 'Name', 'PartName', 'RefDes', 'PartType', 'Type', 'Enabled')
_CACHED_PIN_IDENTITY = ('@record', 'Name', 'StringNumber', 'Orientation', 'Type', 'Enabled', 'Pad')
_SCHEMATIC_ASC_PRICES = re.compile(
    rf'(?:{_DCHXML_CACHED_OWNER}/Part\[1\]|/Schematic\[1\]/Components\[1\]/Part\[\d+\])'
    r'/Suppliers\[1\]/Prices\[1\]/@record')
_DCHXML_CACHED_PATTERN = rf'(?P<placement>{_DCHXML_CACHED_OWNER})/Pattern\[1\]'
_DCHXML_CACHED_CONTOUR = re.compile(
    rf'(?P<owner>{_DCHXML_CACHED_PATTERN}{_DCHXML_PLACED_PAD_SUFFIX})/PadPoints_New\[1\]/'
)
_DCHXML_FOOTPRINT_OWNER = rf'(?P<placement>{_DCHXML_PLACEMENT_OWNER}|{_DCHXML_CACHED_OWNER})/Pattern\[1\]'
_DCHXML_FOOTPRINT_MODEL_FIELD = re.compile(_DCHXML_FOOTPRINT_OWNER + r'/(?P<field>.+)')
_DCHXML_FOOTPRINT_ORIGIN_FIELD = re.compile(_DCHXML_FOOTPRINT_OWNER + r'/Origin[XY]')
_DCHXML_FOOTPRINT_STYLE_FIELD = re.compile(
    rf'(?P<owner>{_DCHXML_FOOTPRINT_OWNER}(?:{_DCHXML_PLACED_PAD_SUFFIX})?)/'
    r'(?:PadTerminal\[(?P<terminal>[1-9]\d*)\]/(?P<terminal_field>ShapeWidth|ShapeHeight|[XY])'
    r'|PadMask_(?:Top|Bot)Segments\[1\]/pt\[(?P<segment>[1-9]\d*)\]/[XY][12]'
    r'|(?P<field>PadHoleType|PadHole|PadHoleH|Pad(?:Width|Height)(?:_New)?|PadAngle|[XY]'
    r'|PadMask_(?:EdgeGap|SegmentGap|SegmentSide)))'
)
_DCHXML_INACTIVE_CONTOUR = 'dchxml-preserved-inactive-contour'
_DCHXML_INACTIVE_DRILL = 'dchxml-preserved-inactive-drill'
DCHXML_DRILL_DISPLAY_PRECISION = 'dchxml-through-drill-display-units'
_DCHXML_PAD_PRECISION = 'dchxml-placed-pad-position-precision'
_DCHXML_PAD_SCALE = 'dchxml-placed-pad-position-scale'
DCHXML_PAD_MM_PRECISION = 'dchxml-pad-position-mm-precision'
DCHXML_ORIGIN_MM_PRECISION = 'dchxml-footprint-origin-mm-precision'
DCHXML_ORIGIN_UNIT_PRECISION = 'dchxml-footprint-origin-unit-precision'
_DCHXML_COPPER_SCALE = 'dchxml-pad-copper-size-scale'
DCHXML_TERMINAL_SCALE = 'dchxml-pad-terminal-scale'
DCHXML_PASTE_PRECISION = 'dchxml-pad-paste-precision'
_DCHXML_TERMINAL_LENGTHS = {'X': ('X', 1), 'Y': ('Y', -1), 'ShapeWidth': ('Width', 1), 'ShapeHeight': ('Height', 1)}
_DCHXML_PAD_ANGLE_PRECISION = 'dchxml-placed-pad-angle-precision'
_DCHXML_CACHED_PAD_SCALE = 'dchxml-cached-pad-position-scale'
_DCHXML_CACHED_PAD_PRECISION = 'dchxml-cached-pad-position-precision'
_DCHXML_CACHED_PAD_ANGLE = 'dchxml-cached-pad-angle-precision'
_DCHXML_PAD_DECIMAL_PLACES = {'mil': 4, 'inch': 6}
_PRIMARY_PAD_TABLE = '/Definition[1]/Pattern[1]/Pads[1]'
# The mask settings are compared separately and never accepted by the key
# rule. Changing them does not select a different pad in the footprint.
_PAD_MASK_FIELDS = ('/PadMask_SegmentSide', '/PadMask_EdgeGap')
_STANDALONE_PATTERN = (r'/Library\[1\]/(?:Patterns\[1\]/Pattern\[\d+\]|'
                       r'Components\[1\]/Component\[\d+\]/Pattern\[1\])')
_STANDALONE_BODY = re.compile(rf'(?P<owner>{_STANDALONE_PATTERN})/(?:Pads|Shapes|Holes)\[1\]/')
_STANDALONE_SYMBOL = r'/Library\[1\]/Components\[1\]/Component\[\d+\]/Parts\[1\]/Part\[\d+\]'
_STANDALONE_SYMBOL_BODY = re.compile(rf'(?P<owner>{_STANDALONE_SYMBOL})/(?:Pins|Shapes)\[1\]/')
_STANDALONE_SYMBOL_MEMBER = re.compile(_STANDALONE_SYMBOL_BODY.pattern + r'(?:Pin|Shape)\[\d+\]')
COMPONENT_DISABLED_SYMBOL_NOTICE = 'inactive-symbol-record'
COMPONENT_ELIXML_GEOMETRIC_FONT = 'component-elixml-geometric-font'
COMPONENT_SYMBOL_HEADER_NOTICE = 'component-symbol-header'
_COMPONENT_SYMBOL_PROJECTION = 'component-disabled-symbol-omission'
FOOTPRINT_DISABLED_DIMENSION_NOTICE = 'inactive-footprint-dimension'
FOOTPRINT_DISABLED_GROUP_NOTICE = 'inactive-footprint-group'
FOOTPRINT_DISABLED_HOLE_NOTICE = 'inactive-footprint-hole'
RECONSTRUCTED_PATTERN_CATALOGUE = 'reconstructed-pattern-catalogue'
_STANDALONE_DIMENSION = re.compile(_STANDALONE_PATTERN + r'/Dimensions\[1\]/Dimension\[\d+\]')
_STANDALONE_HOLE = re.compile(_STANDALONE_PATTERN + r'/Holes\[1\]/Hole\[\d+\]')
_FOOTPRINT_DIMENSION_PROJECTION = 'standalone-disabled-dimension-omission'
_FOOTPRINT_HOLE_PROJECTION = 'standalone-disabled-hole-omission'
XML_VERIFICATION_NOTICES = {'symbol-verification': ('Part', 7), 'pattern-verification': ('Pattern', 4)}
PATTERN_PARAMETER_OPTIONS = 'pattern-parameter-options'
_XML_VERIFICATION_SCOPES = {
    'dchxml': (_CACHE_SLOTS+'/Definition/Part', _COMPONENT_STYLES+'/Definition/Part'),
    'dipxml': ('/Board/CacheLib/Slots/Slot/Definition/Part',),
    'elixml': ('/Library/Components/Component/Parts/Part',),
    'libxml': ('/Library/Patterns/Pattern',),
}
_STANDALONE_PAD = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Pads\[1\]/Pad\[(?P<ordinal>\d+)\]')
_STANDALONE_STYLE_OWNER = rf'(?P<pattern>{_STANDALONE_PATTERN})(?:/Pads\[1\]/Pad\[(?P<pad>[1-9]\d*)\])?'
_STANDALONE_DRILL = re.compile(rf'(?P<owner>{_STANDALONE_STYLE_OWNER})/(?P<field>PadHoleType|PadHole|PadHoleH)')
_STANDALONE_CONTOUR = re.compile(rf'(?P<owner>{_STANDALONE_STYLE_OWNER})/PadPoints(?:_New)?\[1\]/')
_STANDALONE_CONTOUR_COORDINATE = re.compile(
    rf'(?P<owner>{_STANDALONE_STYLE_OWNER})/(?P<table>PadPoints(?:_New)?)\[1\]/pt\[[1-9]\d*\]/[XY]')
_STANDALONE_MODEL_OFFSET = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Model3D\[1\]/Offset\[1\]/[XYZ]')
_STANDALONE_PATTERN_SPACING = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Spacing[123]')
_STANDALONE_HOLE_LENGTH = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Holes\[1\]/Hole\[\d+\]/(?:Diam|HoleDiam)')
_TERMINAL_CONTOUR = re.compile(rf'(?P<table>(?P<owner>{_STANDALONE_STYLE_OWNER})/PadTerminal\[[1-9]\d*\]/ShapePoints\[1\])/')
_STANDALONE_TERMINAL_ANGLE = re.compile(rf'(?P<stack>{_STANDALONE_STYLE_OWNER})(?P<terminal>/PadTerminal\[[1-9]\d*\])/Angle')
_XML_DRILL_FIELDS = {'PadHoleType': 'HoleType', 'PadHole': 'Hole', 'PadHoleH': 'HoleH'}
_LEGACY_XML_ROUND_DRILL_MEMBERSHIP = 'standalone-xml-legacy-round-drill-membership'
_LEGACY_XML_SURFACE_DRILL_MEMBERSHIP = 'standalone-xml-legacy-surface-drill-membership'
_LEGACY_XML_CORNER_MEMBERSHIP = 'standalone-xml-legacy-pad-corner-membership'
_STANDALONE_INACTIVE_DRILL = 'standalone-xml-preserved-inactive-drill'
_STANDALONE_DRILL_DEFAULTS = 'standalone-xml-drill-defaults'
_STANDALONE_INACTIVE_CONTOUR = 'standalone-xml-preserved-inactive-contour'
_STANDALONE_POLYGON_CORNER = 'standalone-xml-preserved-polygon-corner'
_STANDALONE_INACTIVE_CORNER = 'standalone-xml-preserved-inactive-corner'
_STANDALONE_CORNER_PRECISION = 'standalone-xml-corner-precision'
XML_PAD_DEFAULT_NOTICE = 'pad-standard-style'
_LEGACY_FOOTPRINT_XML_PROFILES = ('4.3.0.5', '4.9.5.0')
LEGACY_PCB_PAD_MEMBERSHIP_PROFILES = (*_LEGACY_FOOTPRINT_XML_PROFILES, '5.2.0.1')
_MEASURED_FOOTPRINT_XML_PROFILES = (*_LEGACY_FOOTPRINT_XML_PROFILES, '5.3.5.1')
ELIXML_SAVED_EXTENT_PROFILES = ('4.3.0.5', '5.3.5.1')
_STANDALONE_SHARED_TERMINAL = 'standalone-xml-shared-rectangular-terminal-contour'
_STANDALONE_SHARED_CIRCULAR_TERMINAL = 'standalone-xml-shared-circular-terminal-contour'
_STANDALONE_SHARED_TERMINALS = frozenset({_STANDALONE_SHARED_TERMINAL, _STANDALONE_SHARED_CIRCULAR_TERMINAL})
ELIXML_ROUND_TERMINAL_OUTLINE = 'elixml-legacy-round-terminal-zero-outline'
_STANDALONE_INACTIVE_PASTE = 'standalone-xml-preserved-inactive-paste'
_XML_PASTE_DIMENSIONS = {'Segment_EdgeGap': 'PadMask_EdgeGap', 'Segment_Gap': 'PadMask_SegmentGap',
                         'Segment_Side': 'PadMask_SegmentSide'}
_LIBXML_PAD_KEYS = 'libxml-local-pad-keys'
_ELIXML_PAD_KEYS = 'elixml-local-pad-keys'
_LIBRARY_XML_DRAWING_KEYS = 'standalone-xml-local-drawing-keys'
_LIBRARY_XML_HOLE_KEYS = 'standalone-xml-local-hole-keys'
LIBRARY_XML_STYLE_SIDE = 'standalone-xml-pad-style-side'
LIBRARY_XML_REFLECTED_STYLE_SIDE = 'standalone-xml-reflected-pad-style-side'
_LIBRARY_XML_CENTERED_FRAME = 'standalone-xml-centered-footprint-precision'
_LIBRARY_XML_LEGACY_BINARY_FRAME = 'standalone-xml-legacy-binary-footprint-frame'
_LIBRARY_XML_LEGACY_DRAWING_FRAME = 'standalone-xml-legacy-drawing-frame'
_LIBRARY_XML_SAVED_FRAME = 'standalone-xml-saved-coordinate-frame'
_LIBRARY_XML_TERMINAL_ANGLE = 'standalone-xml-reference-terminal-angle-print'
_XML_INCH_GRID = Fraction(1, 1_000_000)
_ENDPOINT_COMPANION = {'Object1': 'SubObject', 'Object2': 'SubObject',
                       'SubObject1': 'Object', 'SubObject2': 'Object'}
STANDALONE_ASC_PAD_DEFAULT_NOTICE = 'rotated-default-pad'
PATTERN_LIB_PAD_DEFAULT_NOTICE = 'pad-default-status'
_STANDALONE_DRAWING = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Shapes\[1\]/Shape\[\d+\](?=/)')
_STANDALONE_SYMBOL_DRAWING = re.compile(rf'(?P<symbol>{_STANDALONE_SYMBOL})/Shapes\[1\]/Shape\[\d+\](?=/)')
NON_TEXT_DRAWING_CONTENT = 'non-text-drawing-content'
_STANDALONE_MASK_LENGTH = re.compile(
    rf'(?P<owner>{_STANDALONE_STYLE_OWNER})/PadMask_(?:EdgeGap|SegmentGap|SegmentSide|'
    r'(?:Top|Bot)Segments\[1\]/pt\[\d+\]/[XY][12])$')
_STANDALONE_CUSTOM_MASK = re.compile(rf'(?P<owner>{_STANDALONE_STYLE_OWNER})/Custom(?:Swell|Shrink)_New')
_STANDALONE_STACK_LENGTH = re.compile(
    rf'(?P<stack>{_STANDALONE_STYLE_OWNER})(?P<terminal>/PadTerminal\[[1-9]\d*\])?/'
    r'(?P<field>Pad(?:Width|Height)(?:_New)?|PadShape_[XY]|Shape(?:Width|Height)|[XY])')
_STANDALONE_BINARY_GRID = 'standalone-binary-footprint-grid'
_STANDALONE_XML_INCH_PRECISION = 'standalone-xml-inch-precision'
_BINARY_COORDINATE_LIMIT = 100_000.
_PCB_MASK_DEFAULTS = 'pcb-mask-offset-defaults'
_PCB_PANEL_DEFAULTS = 'pcb-layer-visibility-defaults'
_PCB_PREVIOUS_RULES = 'pcb-previous-rules-default'
PCB_DEFAULT_VIA_STYLE = 'pcb-default-via-style'
PCB_XML_DEFAULT_NET_CLASS = 'pcb-xml-default-net-class'
CACHED_LABEL_OPTIONS = 'cached-label-options'
_PCB_STACK_GRID = 'pcb-dip-stack-material-grid'
_PCB_CACHED_POINT_GRID = 'pcb-dip-cached-footprint-grid'
_PCB_RULE_GRID = 'pcb-dip-rule-length-grid'
PCB_PAD_ANGLE_GRID = 'pcb-pad-angle-grid'
PCB_PLACEMENT_ANGLE_GRID = 'pcb-placement-angle-grid'
PCB_BOARD_TEXT_ANGLE_GRID = 'pcb-board-text-angle-grid'
PCB_ASC_PAD_ANGLE_PRECISION = 'pcb-asc-pad-angle-precision'
_PCB_ASC_PAD_CORNER_PRECISION = 'pcb-asc-pad-corner-precision'
_PCB_ASC_PAD_SIZE_PRECISION = 'pcb-asc-pad-size-precision'
_PCB_ASC_CLEARANCE_PRECISION = 'pcb-asc-clearance-precision'
_PCB_XML_PAD_ANGLE_PRECISION = 'pcb-xml-pad-angle-precision'
_PCB_XML_CACHED_PAD_NOTE = 'pcb-xml-cached-pad-note-from-pin'
_PCB_XML_REFERENCE_PIN_LABEL_OMISSION = 'pcb-xml-reference-cached-pin-label-omission'
_PCB_XML_STANDALONE_PAD_LABEL = 'pcb-xml-standalone-pad-style-label'
_PCB_XML_ANGLE_DECIMALS = {
    '4.3.0.5': {'mm': 4, 'mil': 4, 'inch': 6},
    '4.9.5.0': {'mm': 4, 'mil': 4, 'inch': 6},
    '5.2.0.1': {'mm': 4, 'mil': 4, 'inch': 6},
    '5.3.5.1': {'mm': 5, 'mil': 4, 'inch': 6},
}
_PCB_CLASS_INHERITANCE = 'pcb-net-class-inherited-clearance'
_PCB_MARKING_FONT_DEFAULT = 'pcb-dip-marking-monospace-default'
_PCB_XML_RULE_LENGTH_UNITS = 'pcb-xml-rule-and-settings-units'
_PCB_EMPTY_PROJECT_DIR = 'pcb-dip-empty-project-directory'
PCB_DIP_EMPTY_CACHE = 'pcb-dip-empty-cache-directory'
PCB_ASC_CACHE_SUPPLIER_DEFAULTS = 'pcb-asc-cache-supplier-defaults'
PCB_ASC_CACHE_SUPPLIER_FIELDS = ('PartNumber', 'Manufacturer', 'Pattern', 'Supplier', 'Currency')
PCB_ASC_PLACED_SUPPLIER_DEFAULTS = 'pcb-asc-placed-supplier-defaults'
PCB_ASC_PLACED_SUPPLIER_FIELDS = (*PCB_ASC_CACHE_SUPPLIER_FIELDS, 'MainSupplier')
PCB_ASC_SECONDARY_DATASHEET = 'cached-secondary-datasheet'
_PCB_XML_EMPTY_CACHED_SUPPLIER = 'pcb-xml-empty-cached-supplier'
_PCB_XML_EMPTY_PLACED_SUPPLIER = 'pcb-xml-empty-placed-supplier'
PCB_XML_ASSEMBLY_DEFAULT_NOTICE = 'pcb-xml-assembly-object-defaults'
PCB_XML_EMPTY_CACHED_SYMBOL_NOTICE = 'pcb-xml-empty-cached-symbol-state'
PCB_GEOMETRIC_EMPTY_LINE = 'pcb-geometric-empty-line'
PCB_DIP_INHERITED_CLASS_RULES = 'net-class-inherited-layer-rules'
PCB_BINARY_DEFAULT_NOTICES = (_PCB_MASK_DEFAULTS, _PCB_PANEL_DEFAULTS, _PCB_PREVIOUS_RULES,
                              PCB_DIP_INHERITED_CLASS_RULES)
PCB_PREVIOUS_RULE_OMISSIONS = {'asc': 'last-design-rules', 'dipxml': 'previous-design-rules'}
PCB_DRC_PROFILE_NAME = 'drc-profile-name'
_PCB_BOARD = '/Board[1]'
_PCB_SETTINGS = _PCB_BOARD+'/Settings[1]'
_PCB_SHEET = _PCB_BOARD+'/SheetSettings[1]'
_PCB_TITLE_BLOCKS = _PCB_SHEET+'/TitleBlocks[1]'
PCB_ASC_TITLE_BLOCKS_NOTICE = 'sheet-title-blocks'
_PCB_LAYER_PANEL = _PCB_SETTINGS+'/LayerPanel[1]'
_PCB_LAST_DRC = _PCB_BOARD+'/LastDRC[1]'
_PCB_MARKING_MONO = _PCB_BOARD+'/CompFontMono'
_PCB_PROJECT_DIR = _PCB_BOARD+'/ProjectDir'
_PCB_BOARD_PATH = r'/Board\[1\]'
_PCB_SHAPE_PATH = r'/Shapes\[1\]/Shape\[\d+\]'
_PCB_DIMENSION_PATH = r'/Dimensions\[1\]/Dimension\[\d+\]'
_PCB_BOARD_SHAPE = _PCB_BOARD_PATH + _PCB_SHAPE_PATH
PCB_GEOMETRIC_DRAWINGS = frozenset((0, 1, 2, 3, 4, 5, 8, 9))
_PCB_BOARD_DIMENSION = _PCB_BOARD_PATH + _PCB_DIMENSION_PATH
_PCB_PLACED_PATH = _PCB_BOARD_PATH + r'/Components\[1\]/Component\[\d+\]'
_PCB_PLACED_OWNER = re.compile(_PCB_PLACED_PATH + r'(?=/)')
_PCB_MARKING_SELECTOR = (
    r'(?:(?P<label>RefDes|Name|Value|Pattern|Manufacturer|Datasheet)_|'
    r'UserFields\[1\]/UserField\[(?P<custom>\d+)\]/)(?P<side>Silk|Assy)'
)
_PCB_PLACEMENT_ANGLE = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/(?:{_PCB_MARKING_SELECTOR})?Angle')
_PCB_PLACEMENT_CLEARANCE = re.compile(_PCB_PLACED_PATH + '/PlacementClearance')
_PCB_CLEARANCE_DEFAULT = 'pcb-inherited-placement-clearance-default'
_PCB_PLACED_PATTERN = _PCB_PLACED_PATH + r'/Pattern\[1\]'
_PCB_XML_PLACED_METADATA = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/Pattern\[1\]/(?P<field>Pattern_Manufacturer|Datasheet)')
_PCB_XML_PLACED_BASE_NAME = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/BaseName')
_PCB_XML_PLACED_BASE_NAME_RULE = 'pcb-xml-placed-base-name-default'
_PCB_XML_TEMPLATE_NAME_RULE = 'pcb-xml-reference-placed-template-name'
_PCB_XML_TEMPLATE_REFDES_RULE = 'pcb-xml-reference-placed-template-prefix'
PCB_PLACED_PATTERN_PREFIX_DEFAULT = 'placed-pattern-reference-default'
PCB_CONNECTED_LAYER_OMISSION = 'component-connected-layer'
_PCB_PLACED_EXTENT = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/Pattern\[1\]/(?P<axis>Width|Height)')
_PCB_CACHE_PATH = _PCB_BOARD_PATH + r'/CacheLib\[1\]/Slots\[1\]/Slot\[\d+\]/Definition\[\d+\]'
_PCB_CACHE_PATTERN = _PCB_CACHE_PATH + r'/Pattern\[1\]'
_PCB_CACHE_PART = _PCB_CACHE_PATH + r'/Part\[1\]'
_PCB_CACHED_PART = re.compile(_PCB_CACHE_PART)
_PCB_CACHED_DELAY = re.compile(rf'(?P<part>{_PCB_CACHE_PART})/Pins\[1\]/Pin\[[1-9]\d*\]/SignalDelay')
_PCB_CACHE_PIN_LABEL = re.compile(
    rf'{_PCB_BOARD_PATH}/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]'
    r'/Definition\[(?P<definition>\d+)\]/Part\[1\]/Pins\[1\]/Pin\[(?P<pin>\d+)\]/StringNumber'
)
_PCB_XML_ATTACHED_SHAPE = re.compile(
    rf'(?P<container>(?:{_PCB_PLACED_PATTERN}|{_PCB_CACHE_PATTERN}|(?P<symbol>{_PCB_CACHE_PART}))){_PCB_SHAPE_PATH}'
)
_PCB_FOOTPRINT_XML_DRAWING_TYPES = {1: 'Line', 2: 'Rectangle', 3: 'Obround', 4: 'FillRect', 5: 'FillObround',
                                    6: 'Arc', 8: 'Polyline', 9: 'Polygon'}
_PCB_FOOTPRINT_GEOMETRIC_DRAWINGS = frozenset(_PCB_FOOTPRINT_XML_DRAWING_TYPES)
_PCB_SYMBOL_GEOMETRIC_DRAWINGS = frozenset(range(1, 10))
_PCB_XML_PATTERN_OWNER = (
    r'/Board\[1\]/(?:Components\[1\]/Component\[(?P<placed>\d+)\]|'
    r'CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]/Definition\[(?P<definition>\d+)\])'
    r'/Pattern\[1\]'
)
_PAD_ORDINAL = r'/Pads\[1\]/Pad\[(?P<pad>\d+)\]'
_PCB_PAD_PATH = _PCB_XML_PATTERN_OWNER + _PAD_ORDINAL
_PCB_XML_PAD = re.compile(_PCB_PAD_PATH)
_PCB_XML_PAD_DIMENSION = re.compile(
    rf'{_PCB_XML_PATTERN_OWNER}(?:{_PAD_ORDINAL})?/(?P<field>PadHoleType|PadHole|PadHoleH|Pad(?:Width|Height)(?:_New)?)')
_PCB_XML_INACTIVE_DRILL = 'pcb-xml-preserved-inactive-drill'
_PCB_XML_SURFACE_DRILL_MEMBERSHIP = 'dipxml-legacy-surface-drill-membership'
_PCB_XML_THROUGH_DRILL_MEMBERSHIP = 'dipxml-legacy-through-drill-membership'
_PCB_XML_ROUND_DRILL_PRINT = 'pcb-xml-round-drill-diameter-precision'
_PCB_XML_OBROUND_DRILL_PRINT = 'pcb-xml-obround-drill-dimension-precision'
_PCB_XML_DRILL_PRINT_PLACES = {
    '4.3.0.5': {'mm': 4, 'mil': 4, 'inch': 6},
    '4.9.5.0': {'mm': 4},
    '5.3.5.1': {'mm': 5, 'mil': 4, 'inch': 6},
}
_PCB_XML_STACK_SIZE_PRINT = 'pcb-xml-pad-stack-size-precision'
_PCB_XML_STACK_DIMENSIONS = {
    'PadWidth': 'Width', 'PadHeight': 'Height', 'PadWidth_New': 'Width', 'PadHeight_New': 'Height',
}
_PCB_PAD_ANGLE = re.compile(_PCB_PAD_PATH+r'/PadAngle')
_PCB_PAD_CORNER = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER})(?:{_PAD_ORDINAL})?/PadCorner')
_PCB_PAD_SIZE = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER})(?:{_PAD_ORDINAL})?/(?P<field>Pad(?:Width|Height)(?:_New)?)')
_PCB_ASC_ROUND_DRILL = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER})(?:{_PAD_ORDINAL})?/PadHole')
_PCB_ASC_ROUND_DRILL_PRINT = 'pcb-asc-round-drill-diameter-precision'
_PCB_PAD_NAME = re.compile(_PCB_PAD_PATH+r'/Name')
_PCB_PAD_LABEL = re.compile(_PCB_PAD_PATH+r'/(StringNumber|Name)')
_PCB_PAD_LABEL_FIELDS = {'StringNumber': 'Number', 'Name': 'Note'}
_PCB_PAD_IDENTITY_FIELDS = ('@record', 'StringNumber', 'Name', 'PadShape_New', 'SurfacePad', 'Net', 'Via', 'Group')
_PCB_TABLE_PATH = _PCB_BOARD_PATH + r'/Tables\[1\]/Table\[\d+\]'
_PCB_NET_PATH = _PCB_BOARD_PATH + r'/Nets\[1\]/Net\[\d+\]'
_PCB_NET_RULE_COPY = re.compile(rf'(?P<owner>{_PCB_NET_PATH})/(?P<field>Width|Clearance)')
_PCB_NET_IDENTITY = ('@record', 'Name', 'Number', 'Enabled', 'Class')
_PCB_NET_OMITTABLE_FLAGS = ('Locked', 'HideRatlines', 'ShowLength', 'CustomColor')
_PCB_ACTIVE_ROUTE = re.compile(rf'(?P<net>{_PCB_NET_PATH})/Active(?:Line|Point)')
_PCB_PAIR_PATH = _PCB_BOARD_PATH + r'/DifferentialPairs\[1\]/DifferentialPair\[\d+\]'
_PCB_CENTER_PATH = (r'/Board\[1\]/(?:DifferentialPairs\[1\]/DifferentialPair|RemovedDifferentialPairs\[1\]/RemovedDifferentialPair)'
                    r'\[\d+\]/Segments\[1\]/Segment\[\d+\]/CenterPoints\[1\]/CenterPoint\[\d+\]')
_PCB_DISABLED = ('boolean', '', False)
_PCB_ASSEMBLY_OBJECTS = frozenset(f'{_PCB_BOARD}/AssyObj{field}'
                                  for field in ('Silk', 'Borders', 'Marking', 'Board', 'Pads'))
_PCB_ASSEMBLY_DISPLAY = tuple(f'{_PCB_SETTINGS}/{field}'
                             for field in ('AssyPads', 'AssySilk', 'AssyPatBorders', 'AssyBoardOutline'))
_PCB_UNASSIGNED = ('integer', '', -1)
_PCB_OBJECT_MONO = 'pcb-dip-object-monospace-default'
_PCB_UNASSIGNED_SHIELD = 'pcb-dip-unassigned-shield-group'
_PCB_DIP_EMPTY_SUPPLIERS = 'pcb-dip-empty-supplier-slots'
_PCB_DIP_SUPPLIER_OWNER = re.compile(f'{_PCB_CACHE_PART}|{_PCB_PLACED_PATH}')
_PCB_CACHE_GROUP = re.compile(
    rf'(?P<owner>{_PCB_CACHE_PART}|{_PCB_CACHE_PATTERN})/(?P<table>Groups\[1\]|Pattern_Groups\[1\])/(?P<field>.+)'
)
_PCB_DIP_FIELD_DEFAULTS = {
    'PictureFlipped': (59, _PCB_DISABLED, 'pcb-dip-picture-flip-default', re.compile(_PCB_BOARD_SHAPE)),
    'CompFontMono': (61, _PCB_DISABLED, _PCB_MARKING_FONT_DEFAULT, re.compile(_PCB_BOARD_PATH)),
    'FontMono': (61, _PCB_DISABLED, _PCB_OBJECT_MONO, re.compile('|'.join((
        _PCB_BOARD_SHAPE, _PCB_BOARD_DIMENSION, _PCB_PLACED_PATTERN + _PCB_SHAPE_PATH,
        _PCB_PLACED_PATTERN + _PCB_DIMENSION_PATH, _PCB_CACHE_PART + _PCB_SHAPE_PATH,
        _PCB_CACHE_PATTERN + _PCB_SHAPE_PATH, _PCB_CACHE_PATTERN + _PCB_DIMENSION_PATH,
        _PCB_TABLE_PATH + r'/Cells\[1\]/Cell\[\d+\]',
        re.escape(_PCB_TITLE_BLOCKS) + r'/TitleBlock\[\d+\]/Contents\[1\]/Content\[\d+\]',
    )))),
    'DefFontMono': (61, _PCB_DISABLED, _PCB_OBJECT_MONO, re.compile(_PCB_TABLE_PATH)),
    'NameFontMono': (61, _PCB_DISABLED, _PCB_OBJECT_MONO, re.compile(_PCB_CACHE_PART + r'/Pins\[1\]/Pin\[\d+\]')),
    'ShieldGroup': (57, _PCB_UNASSIGNED, _PCB_UNASSIGNED_SHIELD, re.compile('|'.join((
        _PCB_BOARD_PATH, _PCB_PLACED_PATH, _PCB_PLACED_PATTERN + r'/Pads\[1\]/Pad\[\d+\]',
        _PCB_PLACED_PATTERN + _PCB_SHAPE_PATH, _PCB_CACHE_PATTERN + _PCB_SHAPE_PATH,
        _PCB_BOARD_PATH + r'/CopperPours\[1\]/CopperPour\[\d+\]',
        _PCB_NET_PATH + r'/Traces\[1\]/Trace\[\d+\]/Points\[1\]/Point\[\d+\]',
        _PCB_CENTER_PATH + r'/(?:PosPoints\[1\]/PosPoint|NegPoints\[1\]/NegPoint)\[\d+\]',
        _PCB_PAIR_PATH + r'/(?:PosSeparateTraces\[1\]/PosTrace|NegSeparateTraces\[1\]/NegTrace)\[\d+\]/Points\[1\]/Point\[\d+\]',
    )))),
    'PosShieldGroup': (57, _PCB_UNASSIGNED, _PCB_UNASSIGNED_SHIELD, re.compile(_PCB_CENTER_PATH)),
    'NegShieldGroup': (57, _PCB_UNASSIGNED, _PCB_UNASSIGNED_SHIELD, re.compile(_PCB_CENTER_PATH)),
    'TraceShieldGroup': (58, _PCB_UNASSIGNED, _PCB_UNASSIGNED_SHIELD,
                         re.compile(_PCB_BOARD_PATH + r'/CopperPours\[1\]/CopperPour\[\d+\]')),
    'AllowLoops': (62, _PCB_DISABLED, 'pcb-dip-disallow-loops-default', re.compile(_PCB_NET_PATH)),
}
_PCB_STACK_ROW = re.compile(r'/Board\[1\]/LayerStackItems\[1\]/LayerStackItem\[\d+\](?=/)')
_PCB_STACK_UNITS = {'Thickness': 'shared length', 'Constant': 'ratio', 'TraceWidth': 'shared length'}
_PCB_NET_CLASS = _PCB_BOARD_PATH + r'/NetClasses\[1\]/NetClass\[\d+\]'
_PCB_CLASS_PROPERTY = _PCB_NET_CLASS + r'/LayProperties\[1\]/LayProperty\[\d+\]'
_PCB_CLASS_DETAILS = re.compile(rf'(?P<table>{_PCB_CLASS_PROPERTY}/ClearanceDetails\[1\])/(?P<field>[^/]+)')
_PCB_CLASS_CLEARANCES = (
    'PadToCopper', 'PadToPad', 'PadToSmd', 'SmdToCopper', 'SmdToSmd', 'TraceToCopper', 'TraceToPad',
    'TraceToSmd', 'TraceToTrace', 'TraceToVia', 'ViaToCopper', 'ViaToPad', 'ViaToSmd', 'ViaToVia',
)
_PCB_ASC_CLEARANCE_ROW = re.compile(
    rf'(?P<owner>{_PCB_BOARD_PATH}/DRC\[1\]/LayClearances\[1\]/LayClearance\[(?P<row>[1-9]\d*)\])'
    r'/ClearanceDetails\[1\]/(?P<field>[A-Za-z]+)'
)
_PCB_DRC_CLEARANCE = re.compile(
    rf'(?P<profile>{_PCB_BOARD_PATH}/(?P<tag>DRC|LastDRC)\[1\])/LayClearances\[1\]'
    r'/LayClearance\[(?P<row>[1-9]\d*)\]/ClearanceDetails\[1\]/(?P<field>[A-Za-z]+)'
)
# The ASC matrix stores the upper triangle of the DRC object comparisons.
_PCB_ASC_CLEARANCE_AXES = ('Trace', 'Via', 'Pad', 'Smd', 'Copper', 'Drill', 'Board')
_PCB_ASC_CLEARANCE_CELLS = {
    f'{first}To{second}': (row, column)
    for row, first in enumerate(_PCB_ASC_CLEARANCE_AXES[:-1])
    for column, second in enumerate(_PCB_ASC_CLEARANCE_AXES) if column >= row
}
_PCB_RULE_LENGTH = re.compile(
    rf'{_PCB_BOARD_PATH}/(?:DRC|LastDRC)\[1\]/(?:LayClearances\[1\]/LayClearance\[\d+\]/'
    r'(?:ClearanceDetails\[1\]/)?|LaySizes\[1\]/LaySize\[\d+\]/)?[A-Za-z_]+'
    rf'|{_PCB_NET_CLASS}/(?:LayProperties\[1\]/LayProperty\[\d+\]/(?:ClearanceDetails\[1\]/)?)?[A-Za-z_]+'
)
_PCB_XML_LENGTH = re.compile(
    rf'{_PCB_BOARD_PATH}/(?:LayerStackItems\[1\]/LayerStackItem\[\d+\]/Material\[1\]|'
    r'ViaStyles\[1\]/ViaStyle\[\d+\]|Settings\[1\]|Panel\[1\])/[A-Za-z_]+'
)
_PCB_XML_CLASS_CLEARANCE = re.compile(
    rf'(?P<cell>{_PCB_BOARD_PATH}/ClassClearances\[1\]/Cell\[\d+\])'
    r'(?P<layer>/LayerClearances\[1\]/LayerClearance\[\d+\])?/Clearance'
)
_PCB_CACHED_DRAWING = re.compile(
    r'/Board\[1\]/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]'
    r'/Definition\[(?P<definition>\d+)\]/Pattern\[1\]/Shapes\[1\]/Shape\[(?P<shape>\d+)\](?=/)'
)
_DRAWING_POINT = re.compile(r'/Points_New\[1\]/pt\[(?P<point>\d+)\]/(?P<axis>[XY])')
_PCB_MASK_FIELDS = ('SolderMaskSwell', 'PasteMaskShrink')
_DRC_WINDOW_FIELDS = ('ShowList', 'RealTimeMode', 'DRCDone')
_PCB_PANEL_FIELDS = (
    'TopAssy', 'TopMask', 'TopPaste', 'BotAssy', 'BotMask', 'BotPaste', 'Board',
    'TopTerminals', 'BotTerminals', 'TopCourtyard', 'BotCourtyard', 'TopOutline', 'BotOutline',
    'TopDimensions', 'BotDimensions',
)


def pattern_default_value(family, source_format, destination_format, path, before, after):
    """LIB stores an absent and empty pattern default in the same text slot."""
    if family != 'pattern' or not _PATTERN_DEFAULT.fullmatch(path):
        return None
    if destination_format == 'lib' and before == _EMPTY_TEXT and after is None:
        return 'standalone-lib-empty-pattern-default'
    if source_format == 'lib' and destination_format == 'asc' and before is None and after == _EMPTY_TEXT:
        return 'standalone-asc-empty-pattern-default'
    return None


def asc_projected_text(before, after, notice_owners):
    """Account for exact ASC string changes with the corresponding writer notice."""
    quote_rule, encoding_rule = 'asc-text-sanitization', 'asc-text-encoding'
    quoted = notice_owners.get(quote_rule, ())
    encoded = notice_owners.get(encoding_rule, ())
    if not quoted and not encoded:
        return {}
    rules = {}
    for path, fact in before.items():
        kind, unit, stored = fact
        if kind not in ('text', 'unresolved'):
            continue
        owner, _, field = path.rpartition('/')
        quote, encode = owner in quoted, owner in encoded
        if not (quote or encode):
            continue
        if kind == 'text' and isinstance(stored, str):
            value = stored
        elif kind == 'unresolved' and field in ('TypeDefinition', 'SubTypeDefinition') and isinstance(stored, dict):
            # Catalogue selectors retain the key even when ASC changes their label.
            name = stored.get('Name')
            if not isinstance(name, tuple) or len(name) != 3 or name[:2] != ('text', '') or not isinstance(name[2], str):
                continue
            value = name[2]
        else:
            continue
        sanitized = value.translate(_ASC_QUOTED_TEXT) if quote else value
        converted = windows_1252_text(sanitized) if encode else sanitized
        if converted == value:
            continue
        projected = {**stored, 'Name': ('text', '', converted)} if kind == 'unresolved' else converted
        if after.get(path) != (kind, unit, projected):
            continue
        if sanitized == value:
            rules[path] = encoding_rule
        elif sanitized == converted:
            rules[path] = quote_rule
        else:
            rules[path] = 'asc-text-sanitization-and-encoding'
    return rules


def schematic_active_sheet(before, after, left, right, destination):
    """Verify ASC's absent selection and the first-page fallback."""
    old, new = left.get(_ACTIVE_PAGE), right.get(_ACTIVE_PAGE)
    if old is None or new is None or isinstance(before, dict):
        return {}
    if destination == 'asc' and old[:2] == ('reference', '') and new == _NO_REFERENCE:
        page = old[2]
        rule = 'schematic-asc-omits-active-sheet'
    elif destination in ('dch', 'dchxml') and old == _NO_REFERENCE and new == ('reference', '', _FIRST_PAGE):
        page = _FIRST_PAGE
        rule = 'schematic-first-sheet-default'
    else:
        return {}
    original, saved = (document.select(page) for document in (before, after))
    if len(original) == len(saved) == 1 and all(original[0].get(field) == saved[0].get(field)
                                               for field in ('Name', 'PageHiddenId')):
        return {_ACTIVE_PAGE: rule}
    return {}


def schematic_xml_active_viewport(before, after, left, right, owners, *, load_wire):
    """Verify that the current view was stored on the same displayed sheet."""
    if len(owners) != 1 or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    owner, = owners
    source = before.one('/Schematic')
    active = source.target('ActivePage')
    if owner != (active.path if active is not None else _FIRST_PAGE):
        return {}
    earlier, saved = (doc.select(owner) for doc in (before, after))
    if len(earlier) != 1 or len(saved) != 1 or earlier[0]['Name'] != saved[0]['Name']:
        return {}
    previous, sheet = earlier[0], saved[0]
    tree = load_wire()
    units = tree.metadata.get('units')
    rows = tree.select(f'/Source/Schematic/SheetSettings/Sheets/Sheet[{sheet.ordinal+1}]')
    if units not in UNIT_NAMES or len(rows) != 1:
        return {}
    wire, = rows
    if wire.scalar('Name') != sheet['Name'] or wire.scalar('Id') != sheet.ordinal:
        return {}
    units = LengthUnits(units)
    fields = (('Xpos', 'PageXPos', 'XPos', 1), ('Ypos', 'PageyPos', 'YPos', -1))
    if any(not _exact_xml_length(_asc_scalar(wire, printed), before.root[root], sheet[page], units, sign)
           for root, page, printed, sign in fields):
        return {}
    scale = previous['PageScale']
    if scale*100 != before.root['Scale']:
        scale = before.root['Scale']/100
    printed = _asc_scalar(wire, 'Scale')
    if (printed is None or printed.arguments[0].kind != 'number' or printed.arguments[0].unit
            or not _number_equals(printed.values[0], scale) or sheet['PageScale'] != scale):
        return {}
    paths = [owner+'/'+field for field in ('PageScale', 'PageXPos', 'PageyPos')]
    if after.one('/Schematic').target('ActivePage') == sheet:
        paths.extend('/'+root for root, projected in (('Scale', scale*100), ('Xpos', sheet['PageXPos']),
                                                    ('Ypos', sheet['PageyPos'])) if after.root[root] == projected)
    return {path: SCHEMATIC_XML_ACTIVE_VIEWPORT for path in paths if path in left and path in right
            and left[path] != right[path]}


def _authored_title_block(slot):
    return bool(slot['Name'] or slot['Width'] or slot['Height'] or any(child.children() for child in slot.children()))


def schematic_asc_title_blocks(before, after, left, right, owners):
    """Verify the empty ASC slot corresponding to a reported authored title block."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    verified = set()
    for owner in owners:
        slot = _SCHEMATIC_TITLE_BLOCK.fullmatch(owner)
        if slot is None:
            continue
        page = slot['page']
        if any(left.get(page+'/'+field) != right.get(page+'/'+field) for field in ('@record', 'Name', 'PageHiddenId')):
            continue
        original, saved = (model.select(owner) for model in (before, after))
        if len(original) == len(saved) == 1 and _authored_title_block(original[0]) and not _authored_title_block(saved[0]):
            verified.add(owner)
    if not verified:
        return {}
    return {path: SCHEMATIC_ASC_TITLE_BLOCKS_NOTICE for path in left.keys() | right.keys()
            if left.get(path) != right.get(path) and (slot := _SCHEMATIC_TITLE_BLOCK.match(path)) is not None
            and slot['slot'] in verified}


def unavailable_pad_assignment(before, after, left, right, owners, rule, *, verified_labels=()):
    rules = {}
    for owner in owners:
        pad, number = owner+'/Pad', owner+'/Number'
        old_number = left.get(number)
        if (old_number is None or old_number[:2] != ('integer', '') or old_number[2] < 0
                or right.get(number) != ('integer', '', -1)):
            continue
        old_pad, saved_pad = left.get(pad), right.get(pad)
        if old_pad == ('unresolved', '', {'Index': old_number}) and saved_pad == _NO_REFERENCE:
            rules[pad] = rules[number] = rule
        elif old_pad == saved_pad == _NO_REFERENCE:
            rules[number] = rule
        elif old_pad is None and saved_pad is None and not isinstance(before, dict):
            # The native delta omits an unchanged null reference. Verify both pins.
            original, saved = before.select(owner), after.select(owner)
            if (len(original) == len(saved) == 1
                    and original[0].get('Pad') is saved[0].get('Pad') is None
                    and original[0].get('Name') == saved[0].get('Name')
                    and (original[0].get('StringNumber') == saved[0].get('StringNumber')
                         or owner+'/StringNumber' in verified_labels)):
                rules[number] = rule
    return rules


SCHEMATIC_PIN_LABEL_CONFLICT = 'schematic-pin-label-conflict'
SCHEMATIC_INACTIVE_PAD_ASSIGNMENT = 'inactive-pad-assignment'
UNAVAILABLE_PAD_KEY = 'unavailable-xml-pad-key'


def unavailable_pin_key(pin):
    key = pin['Number']
    return key if getattr(pin.get('Pad'), 'selectors', None) == {'Index': key} else None


def schematic_pin_label_matches(old, new, destination, *, inactive_assignment=False):
    """Verify a projected label against the physical output selection."""
    if old.type not in ('CachedPin', 'Pin') or old.type != new.type or not old['Enabled'] or not new['Enabled']:
        return False
    if any(old.get(field) != new.get(field) for field in ('Name', 'Type', 'Orientation')):
        return False
    first_part, last_part = old.parent.parent, new.parent.parent
    if (first_part['PartType'] != 0 or last_part['PartType'] != 0
            or any(first_part.get(field) != last_part.get(field) for field in ('Name', 'RefDes', 'PartName'))):
        return False
    first, last = old.get('Pad'), new.get('Pad')
    pin_label = old['StringNumber']
    if isinstance(last, _diptrace_native.Record):
        if (not isinstance(first, _diptrace_native.Record) or first.path != last.path
                or any(first.get(field) != last.get(field) for field in ('Name', 'StringNumber'))):
            return False
        pad_label = last['StringNumber']
        table = last.parent
    else:
        if isinstance(first, _diptrace_native.Record):
            if (destination != 'dchxml' or not inactive_assignment
                    or not isinstance(last, _diptrace_native.UnresolvedReference)):
                return False
            key = last.selectors.get('Index')
            if type(key) is not int or key < 0:
                return False
        # The selector may change independently. It must still point to no pad.
        wrapper = last_part.parent if new.type == 'CachedPin' else last_part
        footprint = wrapper.child('Pattern') if wrapper.child_count('Pattern') else None
        table = footprint.child('Pads') if footprint is not None and footprint.child_count('Pads') else None
        pad_label = ''
    if table is None or not pin_label or pin_label.lower() == pad_label.lower():
        return False
    pads = table.children('Pad')[1:-1]
    if destination == 'dch':
        pads = [pad for pad in pads if pad.get('Number_New') == pad.ordinal]
    if isinstance(last, _diptrace_native.Record) and not any(pad.path == last.path for pad in pads):
        return False
    labels = Counter(pad['StringNumber'].lower() for pad in pads)
    expected = pad_label if pad_label and labels[pad_label.lower()] == 1 else ''
    return labels[pin_label.lower()] == 1 and new['StringNumber'] == expected


def schematic_pin_label_projection(before, after, left, right, owners, destination, *, inactive_assignments=()):
    """Account for reported label adjustments on pins at their original positions."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    rules = {}
    for owner in owners:
        original, saved = (model.select(owner) for model in (before, after))
        if len(original) != 1 or len(saved) != 1:
            continue
        old, new = original[0], saved[0]
        if not schematic_pin_label_matches(old, new, destination, inactive_assignment=owner in inactive_assignments):
            continue
        if isinstance(new.get('Pad'), _diptrace_native.Record) and left.get(owner+'/Pad') != right.get(owner+'/Pad'):
            continue
        path = owner+'/StringNumber'
        if left.get(path) == ('text', '', old['StringNumber']) and right.get(path) == ('text', '', new['StringNumber']):
            rules[path] = SCHEMATIC_PIN_LABEL_CONFLICT
    return rules


def _drc_facts(profile, *, current=False):
    root = profile.path
    result = {}
    for row in profile.walk(include_self=True):
        names = row.field_names()
        if current and row == profile:
            names = (name for name in names if name not in _DRC_WINDOW_FIELDS)
        result[row.path.removeprefix(root)] = (row.type, {name: row.get(name) for name in names if row.has(name)})
    return result


def pcb_xml_default_net_class(before, after, left, right, owners, version):
    scope = '/Board/NetClasses/NetClass'
    if _PCB_BOARD not in owners or before.select(scope) or not before.select('/Board/Nets/Net'):
        return {}
    classes = after.select(scope)
    vias = after.select('/Board/ViaStyles/ViaStyle')
    if len(classes) != 1 or not vias:
        return {}
    default, = classes
    if after.one('/Board').target('DefaultClass') != default:
        return {}
    if {row.kind for row in default.children()} != {'LayProperties', 'AllowedVias', 'RouteLayers'}:
        return {}
    layers = default.select('LayProperties/LayProperty')
    allowed = default.select('AllowedVias/ViaStyle')
    if (len(layers) != 1 or len(allowed) != 1 or allowed[0].target('Via') != vias[0]
            or default.select('RouteLayers/Item')):
        return {}

    units = LengthUnits(after.root.get('Units', 'mm'))

    def printed(length):
        return units.to_shared(units.from_shared(length))

    fields = {'Name': 'Default', 'Type': 0, 'HiddenID': 0, 'AllLayers': True, 'AllVias': True,
              'CheckLength': False, 'PerformDRC': False, 'Phase': printed(6.), 'Phase_ErrorLength': printed(15.),
              'LengthDelta': printed(7.62), 'MaxUncoupledLength': printed(30.), 'Tolerance': printed(6.),
              'FixedLength': -1., 'RoutePriority': False, 'PriorityValue': 1 if version >= 60 else 0, 'RouteMaxVias': False,
              'MaxViasValue': 10_000, 'RouteMaxIncorrectWay': False, 'MaxIncorrectWayValue': 30_000.,
              'RouteAllLayers': True}
    layer, = layers
    layer_fields = {'Width': 0., 'Clearance': 0., 'MinWidth': printed(.03), 'MaxWidth': printed(300.),
                    'DifClearance': -1., 'Neck_Width': -1., 'Neck_DifClearance': -1., 'Neck_MaxLength': -1.,
                    'LayerName': ''}
    if (any(default[key] != value for key, value in fields.items()) or layer.target('Layer') is not None
            or any(layer[key] != value for key, value in layer_fields.items())):
        return {}
    details = layer.select('ClearanceDetails')
    if len(details) != 1 or any(details[0].get(field, -1.) != -1. for field in details[0].field_names()):
        return {}
    verified = {_PCB_BOARD+'/NetClasses[1]/@record', details[0].path+'/@record'}
    for collection in ('LayProperties', 'AllowedVias', 'RouteLayers'):
        verified.add(default.one(collection).path+'/@record')
    for record, names in ((default, (*fields, 'Id')), (layer, (*layer_fields, 'Lay', 'Layer')),
                          (allowed[0], ('Id', 'Via'))):
        verified.update(record.path+'/'+name for name in (*names, '@record'))
    accepted = dict.fromkeys((right.keys() - left.keys()) & verified, PCB_XML_DEFAULT_NET_CLASS)
    selection = _PCB_BOARD+'/DefaultClass'
    if left.get(selection, _NO_REFERENCE) == _NO_REFERENCE and right.get(selection) == ('reference', '', default.path):
        accepted[selection] = PCB_XML_DEFAULT_NET_CLASS
    zero = ('number', 'shared length', 0.)
    routing = _PCB_BOARD+'/Settings[1]/Routing[1]/'
    for field in ('TraceWidth', 'TraceClearance'):
        path = routing+field
        if left.get(path) in (None, ('null', 'shared length', None)) and right.get(path) == zero:
            accepted[path] = PCB_XML_DEFAULT_NET_CLASS
    for net in before.select('/Board/Nets/Net'):
        owner = net.path+'/'
        identity = ('@record', 'Name', 'Enabled', 'Class')
        if any(left.get(owner+field) != right.get(owner+field) for field in identity):
            continue
        for field in ('Width', 'Clearance'):
            path = owner+field
            if left.get(path) == ('number', 'shared length', -1.) and right.get(path) == zero:
                accepted[path] = PCB_XML_DEFAULT_NET_CLASS
    return accepted


def pcb_default_via_style(before, after, left, right, owners, *, default_class_rules=()):
    scope = '/Board/ViaStyles/ViaStyle'
    if _PCB_BOARD not in owners or before.select(scope):
        return {}
    styles = after.select(scope)
    if len(styles) != 1:
        return {}
    style, = styles
    if (style['Name'] != 'Default' or style['Id'] != 0 or style['Size'] != 0 or style['HoleSize'] != 0
            or not style['Through'] or any(use.source.path+'/Via' not in default_class_rules or use.name != 'Via'
                                           for use in style.incoming())):
        return {}
    return {path: PCB_DEFAULT_VIA_STYLE for path in right.keys() - left.keys()
            if path == _PCB_BOARD+'/ViaStyles[1]/@record' or path.startswith(style.path+'/')}


def pcb_cached_label_omissions(left, right, owners):
    """Verify a neutral layout at the same reported cached user field."""
    rules = {}
    for owner in owners:
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key)
               for key in ('@record', 'Name', 'Value', 'Type')):
            continue
        for field in ('Show', 'Align', 'Horz', 'Vert', 'X', 'Y', 'Angle'):
            path = owner+'/'+field
            previous, saved = left.get(path), right.get(path)
            if previous and saved == (*previous[:2], 0) and previous[2] != 0:
                rules[path] = CACHED_LABEL_OPTIONS
    return rules


def pcb_xml_omitted_connected_layer(before, after, left, right, owners):
    """Verify the warned omission of a placement's independent layer selection."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    rules = {}
    for owner in owners:
        if re.fullmatch(_PCB_PLACED_PATH, owner) is None:
            continue
        layer, ordinal = owner+'/Layer', owner+'/ConnectedLayer'
        original, saved = (doc.select(owner) for doc in (before, after))
        if len(original) != 1 or len(saved) != 1:
            continue
        a, b = original[0], saved[0]
        if (any(a.get(field) != b.get(field) for field in ('RefDes', 'UpdateId', 'Type'))
                or any(bool(a.get(field)) != bool(b.get(field)) for field in ('BottomSide', 'Flipped'))):
            continue
        target = a.target('Layer')
        if (target is not None and left.get(layer) == ('reference', '', target.path)
                and right.get(layer) == _NO_REFERENCE
                and left.get(ordinal) == ('integer', '', target.ordinal)
                and right.get(ordinal) == ('integer', '', -1)):
            rules[layer] = rules[ordinal] = PCB_CONNECTED_LAYER_OMISSION
    return rules


def pcb_xml_placed_template_metadata(before, after, left, right):
    """Verify metadata that DIPXML takes from the placement's template."""
    matches = {path: match for path in left.keys() | right.keys()
               if left.get(path) != right.get(path)
               and (match := _PCB_XML_PLACED_METADATA.fullmatch(path) or _PCB_XML_PLACED_BASE_NAME.fullmatch(path))}
    if not matches or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    old, new = ({row.path: row for row in doc.select('/Board/Components/Component')} for doc in (before, after))
    rules = {}
    for path, match in matches.items():
        owner = match['owner']
        original, saved = old.get(owner), new.get(owner)
        if original is None or saved is None or any(original.get(k) != saved.get(k)
                                                    for k in ('RefDes', 'Name', 'HiddenId')):
            continue
        template = original.child('Pattern').get('Name')
        if template != saved.child('Pattern').get('Name'):
            continue
        if match.re is _PCB_XML_PLACED_BASE_NAME:
            if template and original.get('BaseName') == '' and right.get(path) == ('text', '', template):
                rules[path] = _PCB_XML_PLACED_BASE_NAME_RULE
            continue
        field = match['field']
        name = 'Manufacturer' if field == 'Pattern_Manufacturer' else field
        value = original.get(name)
        if not isinstance(value, str) or saved.get(name) != value:
            continue
        fact = right.get(path)
        if fact == ('text', '', value) or (not value and fact is None):
            rules[path] = 'pcb-xml-placed-template-metadata'
    return rules


def pcb_omitted_placed_pattern_prefix(left, right, owners):
    rules = {}
    for owner in owners:
        component = owner.removesuffix('/Pattern[1]')
        path = owner+'/RefDes'
        if (component != owner and re.fullmatch(_PCB_PLACED_PATH, component) and path not in right
                and left.get(path, ())[:2] == ('text', '')
                and all(left.get(component+'/'+key) == right.get(component+'/'+key)
                        for key in ('@record', 'Name', 'RefDes', 'HiddenId'))):
            rules[path] = PCB_PLACED_PATTERN_PREFIX_DEFAULT
    return rules


def pcb_binary_defaults(before, after, left, right, owners):
    """Verify DIP's materialization of absent settings without changing the model."""
    board, settings, panel = _PCB_BOARD, _PCB_SETTINGS, _PCB_LAYER_PANEL
    defaults = {}
    if owners.get(_PCB_MASK_DEFAULTS, set()) & {board, settings}:
        defaults.update({settings+'/'+name: (('number', 'shared length', 0), _PCB_MASK_DEFAULTS)
                         for name in _PCB_MASK_FIELDS})
    if owners.get(_PCB_PANEL_DEFAULTS, set()) & {board, settings, panel}:
        defaults.update({panel+'/'+name: (('boolean', '', True), _PCB_PANEL_DEFAULTS)
                         for name in _PCB_PANEL_FIELDS})
        paths = {path for path in right if path.startswith(panel+'/')}
        if paths == {panel+'/'+name for name in (*_PCB_PANEL_FIELDS, '@record')} and all(
            right[panel+'/'+name] == ('boolean', '', True) for name in _PCB_PANEL_FIELDS
        ):
            defaults[panel+'/@record'] = (('record', '', 'PcbLayerPanel'), _PCB_PANEL_DEFAULTS)
    rules = {path: rule for path, (fact, rule) in defaults.items() if path not in left and right.get(path) == fact}
    if (board in owners.get(_PCB_PREVIOUS_RULES, ()) and hasattr(before, 'select') and hasattr(after, 'select')
            and before.select('/Board/DRC') and not before.select('/Board/LastDRC')):
        active, saved = (after.select('/Board/'+name) for name in ('DRC', 'LastDRC'))
        if len(active) == len(saved) == 1 and _drc_facts(active[0], current=True) == _drc_facts(saved[0]):
            rules.update((path, _PCB_PREVIOUS_RULES) for path in right.keys() - left.keys()
                         if path.startswith(_PCB_LAST_DRC+'/'))
    return rules


def pcb_title_block_projection(before, after, left, right, destination, owners):
    """Account for title slots separately from the reported loss of authored blocks."""
    scope = _PCB_TITLE_BLOCKS
    marker = scope+'/@record'
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    if destination == 'asc' and scope in owners and marker in left and marker not in right:
        present, absent, original, converted = left, right, before, after
    elif destination in ('dip', 'dipxml') and marker in right and marker not in left:
        present, absent, original, converted = right, left, after, before
    else:
        return {}

    tables = original.select(scope)
    if len(tables) != 1 or converted.select(scope):
        return {}
    slots = tables[0].children('TitleBlock')
    if not slots or (destination != 'asc' and len(slots) != 6):
        return {}
    authored = {slot.path for slot in slots if _authored_title_block(slot)}
    if destination != 'asc' and authored:
        return {}
    if destination == 'dipxml' and (not before.select(_PCB_SHEET)
                                   or any(slot['Position'] != index for index, slot in enumerate(slots))):
        return {}

    blank = 'pcb-empty-title-slots'
    rules = {marker: PCB_ASC_TITLE_BLOCKS_NOTICE if authored else blank}
    slot_rules = {slot.path: PCB_ASC_TITLE_BLOCKS_NOTICE if slot.path in authored else blank for slot in slots}
    for path in present.keys() - absent.keys():
        if path.startswith(scope+'/'):
            slot = path[len(scope)+1:].partition('/')[0]
            if rule := slot_rules.get(scope+'/'+slot):
                rules[path] = rule
    return rules


def pcb_omitted_previous_rules(before, after, left, right, owners, accepted, *, destination):
    """Account for an omitted check snapshot after verifying the active rules."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    previous = _PCB_LAST_DRC
    omission = PCB_PREVIOUS_RULE_OMISSIONS[destination]
    if previous not in owners.get(omission, ()):
        return {}
    old, active, original = before.select('/Board/LastDRC'), after.select('/Board/DRC'), before.select('/Board/DRC')
    if len(old) != 1 or len(active) != 1 or len(original) != 1 or after.select('/Board/LastDRC'):
        return {}
    rules = _drc_facts(original[0], current=True)
    saved = _drc_facts(active[0], current=True)
    if pcb_omitted_drc_profile_name(left, right, owners.get(PCB_DRC_PROFILE_NAME, ())):
        saved[''][1]['Name'] = rules[''][1]['Name']
    identical = rules == _drc_facts(old[0])
    if rules.keys() != saved.keys():
        return {}
    active_path = original[0].path
    for row, (kind, fields) in rules.items():
        new_kind, new_fields = saved[row]
        if kind != new_kind:
            return {}
        for field in fields.keys() | new_fields.keys():
            if fields.get(field) == new_fields.get(field):
                continue
            proof = accepted.get(active_path+row+'/'+field)
            if proof is None or (identical and proof != _PCB_XML_RULE_LENGTH_UNITS):
                return {}
    rule = 'pcb-duplicate-previous-rules' if identical else omission
    return {path: rule for path in left.keys() - right.keys()
            if path.startswith(previous+'/')}


def pcb_omitted_drc_profile_name(left, right, owners):
    owner = _PCB_BOARD+'/DRC[1]'
    path = owner+'/Name'
    original = left.get(path)
    if (owner in owners and original is not None and original[:2] == ('text', '') and original[2]
            and right.get(path) == ('text', '', '')):
        return {path: PCB_DRC_PROFILE_NAME}
    return {}


def pcb_asc_cache_supplier_defaults(left, right, owners):
    """Account for exact empty fields emitted for a cached symbol by PCB ASC."""
    members = {*PCB_ASC_CACHE_SUPPLIER_FIELDS, '@record'}
    unexpected = set()
    for path in right:
        part, separator, field = path.partition('/Suppliers[1]/')
        if separator and field not in members:
            unexpected.add(part)
    rules = {}
    for owner in owners:
        if not _PCB_CACHED_PART.fullmatch(owner):
            continue
        supplier = owner+'/Suppliers[1]/'
        defaults = {supplier+name for name in PCB_ASC_CACHE_SUPPLIER_FIELDS}
        blanks = {path for path in defaults if path not in left and right.get(path) == _EMPTY_TEXT}
        rules.update(dict.fromkeys(blanks, PCB_ASC_CACHE_SUPPLIER_DEFAULTS))
        record = supplier+'@record'
        if (blanks == defaults and record not in left and right.get(record) == ('record', '', 'Suppliers')
                and owner not in unexpected):
            rules[record] = PCB_ASC_CACHE_SUPPLIER_DEFAULTS
    return rules


def pcb_asc_placed_supplier_fields(placement):
    sections = placement.children('Suppliers')
    if len(sections) != 1 or sections[0].arguments:
        return {}
    rows = sections[0].children()
    if (len(rows) == len(PCB_ASC_PLACED_SUPPLIER_FIELDS)
            and {row.kind for row in rows} == set(PCB_ASC_PLACED_SUPPLIER_FIELDS)
            and all(len(row.arguments) == 1 and not row.children() for row in rows)):
        return {row.kind: row for row in rows}
    return {}


def pcb_asc_empty_placed_supplier(placement):
    fields = pcb_asc_placed_supplier_fields(placement)
    if fields and all(field.values == (('N',) if name == 'MainSupplier' else ('',)) for name, field in fields.items()):
        return fields['MainSupplier'].parent
    return None


def pcb_asc_placed_supplier_defaults(left, right, owners, load_asc, *, projected_text=()):
    """Verify defaults added to the supplier slots on a matched placement."""
    suffix = '/Suppliers[1]/'
    candidates = defaultdict(dict)
    for path, fact in right.items():
        owner, separator, field = path.partition(suffix)
        if separator and owner in owners:
            candidates[owner][field] = fact
    occupied = {path.partition(suffix)[0] for path in left if suffix in path}
    expected = dict.fromkeys(PCB_ASC_CACHE_SUPPLIER_FIELDS, _EMPTY_TEXT)
    expected['MainSupplier'] = _PCB_DISABLED
    rules = {}
    if not candidates:
        return rules
    for row in load_asc().select('/Board/Components/Component'):
        owner = row.path
        if owner not in candidates or not _pcb_supplier_owner_kind(owner, left, right, projected_text=projected_text):
            continue
        number = _asc_scalar(row, 'Number')
        if number is None or type(number.values[0]) is not int or number.values[0] != int(owner.rsplit('[', 1)[1][:-1]) - 1:
            continue
        fields = pcb_asc_placed_supplier_fields(row)
        if tuple(fields) != PCB_ASC_PLACED_SUPPLIER_FIELDS:
            continue
        verified = {name for name, default in expected.items() if candidates[owner].get(name) == default
                    and owner+suffix+name not in left
                    and fields[name].values == (('N',) if name == 'MainSupplier' else ('',))}
        if owner not in occupied and candidates[owner].get('@record') == ('record', '', 'Suppliers'):
            if verified != expected.keys():
                continue
            verified.add('@record')
        rules.update(dict.fromkeys((owner+suffix+name for name in verified), PCB_ASC_PLACED_SUPPLIER_DEFAULTS))
    return rules


def _matched_secondary_datasheet_owners(before, after, owners):
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return
    slots = defaultdict(set)
    for owner in owners:
        if _PCB_CACHED_PART.fullmatch(owner):
            slots[owner.split('/Definition[', 1)[0]].add(owner)

    fields = ('Name', 'PartName', 'RefDes', 'PartType', 'Type', 'Enabled')
    for slot, parts in slots.items():
        old, new = (doc.select(slot+'/Definition/Part') for doc in (before, after))
        if len(old) < 2 or len(old) != len(new):
            continue
        identities = tuple(tuple((row.type, *(row.get(field) for field in fields)) for row in rows)
                           for rows in (old, new))
        if (identities[0] != identities[1] or old[0].get('Datasheet', '') != new[0].get('Datasheet', '')):
            continue
        matches = Counter(identities[0])
        for row, identity in zip(old[1:], identities[0][1:], strict=True):
            if row.path in parts and matches[identity] == 1:
                yield row.path


def pcb_asc_cached_datasheets(before, after, left, right, owners):
    """Verify ASC's reported single-datasheet projection on a matching cache slot."""
    candidates = (owner for owner in owners
                  if (path := owner+'/Datasheet') not in right and left.get(path, ())[:2] == ('text', ''))
    return {owner+'/Datasheet': PCB_ASC_SECONDARY_DATASHEET
            for owner in _matched_secondary_datasheet_owners(before, after, candidates)}


def pcb_dip_secondary_datasheet_defaults(before, after, left, right):
    """Verify an empty secondary datasheet slot created on a DIP save."""
    candidates = (path.rpartition('/')[0] for path in right.keys() - left.keys()
                  if path.endswith('/Datasheet') and right[path] == _EMPTY_TEXT)
    return {owner+'/Datasheet': 'pcb-dip-empty-secondary-datasheet'
            for owner in _matched_secondary_datasheet_owners(before, after, candidates)}


def _pcb_supplier_owner_kind(owner, left, right, *, projected_text=()):
    if _PCB_CACHED_PART.fullmatch(owner):
        kind, identity = 'cached', ('@record', 'Name', 'PartName', 'RefDes', 'PartType', 'Type')
    elif re.fullmatch(_PCB_PLACED_PATH, owner):
        kind, identity = 'placed', ('@record', 'Name', 'RefDes', 'HiddenId')
    else:
        return None
    for field in identity:
        path = owner+'/'+field
        if left.get(path) != right.get(path) and (field != 'Name' or path not in projected_text):
            return None
    return kind


def pcb_supplier_defaults(before, after, left, right, destination, version):
    """Verify blank locators and counted empty price tables on retained suppliers."""
    if destination == 'dip' and version is not None and version >= 51:
        present, absent, rule = right, left, _PCB_DIP_EMPTY_SUPPLIERS
    elif destination == 'asc':
        present, absent, rule = left, right, 'pcb-omitted-empty-supplier-locator'
    else:
        return {}
    locator = '/Suppliers[1]/SourceLocator'
    prices = '/Suppliers[1]/Prices[1]/@record'
    rules = {}
    for path, fact in present.items():
        if path.endswith(locator):
            owner = path.removesuffix(locator)
            if (path not in absent and fact == _EMPTY_TEXT
                    and left.get(owner+'/Suppliers[1]/@record') == right.get(owner+'/Suppliers[1]/@record')
                    and _pcb_supplier_owner_kind(owner, left, right)):
                rules[path] = rule
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return rules
    document = after if destination == 'dip' else before
    for path, fact in present.items():
        if not path.endswith(prices) or path in absent or fact != ('record', '', 'Prices'):
            continue
        owner = path.removesuffix(prices)
        if _pcb_supplier_owner_kind(owner, left, right) != 'placed':
            continue
        supplier = owner+'/Suppliers[1]'
        ordered = [model.select(supplier) for model in (before, after)]
        if any(len(rows) != 1 for rows in ordered):
            continue
        first, last = (rows[0] for rows in ordered)
        if (all(first.get(field) == last.get(field) for field in PCB_ASC_PLACED_SUPPLIER_FIELDS)
                and not document.one(path.removesuffix('/@record')).child_count()):
            rules[path] = 'pcb-placed-supplier-empty-price-table'
    return rules


def pcb_xml_empty_suppliers(left, right, reported_preferences):
    """Account for omitting an unassigned supplier on the same symbol or placement."""
    separator = '/Suppliers[1]/'
    retained = {path.partition(separator)[0] for path in right if separator in path}
    suppliers = defaultdict(dict)
    for path, fact in left.items():
        owner, found, field = path.partition(separator)
        if found and owner not in retained and _PCB_DIP_SUPPLIER_OWNER.fullmatch(owner):
            suppliers[owner][field] = fact

    rules = {}
    defaults = dict.fromkeys((*PCB_ASC_CACHE_SUPPLIER_FIELDS, 'SourceLocator'), _EMPTY_TEXT)
    defaults.update({'@record': ('record', '', 'Suppliers'), 'MainSupplier': _PCB_DISABLED,
                     'Prices[1]/@record': ('record', '', 'Prices')})
    for owner, fields in suppliers.items():
        kind = _pcb_supplier_owner_kind(owner, left, right)
        if not kind or fields.get('@record') != ('record', '', 'Suppliers'):
            continue
        supplier = owner + '/Suppliers[1]'
        preference = (kind == 'placed' and supplier in reported_preferences
                      and fields.get('MainSupplier') == ('boolean', '', True))
        if not all(defaults.get(field) == fact or (field == 'MainSupplier' and preference)
                   for field, fact in fields.items()):
            continue
        rule = _PCB_XML_EMPTY_CACHED_SUPPLIER if kind == 'cached' else _PCB_XML_EMPTY_PLACED_SUPPLIER
        rules.update((supplier+'/'+field, rule) for field in fields)
        if preference:
            rules[supplier+'/MainSupplier'] = SUPPLIER_PREFERENCE
    return rules


def pcb_xml_empty_cached_symbol_state(after, left, right, owners):
    """Account for enabling a reported footprint-only cache entry."""
    if not hasattr(after, 'select'):
        return {}
    identity = ('@record', 'Name', 'RefDes', 'PartName', 'PartType', 'Type', 'Width', 'Height',
                'Origin_X', 'Origin_Y', 'ModelType', 'ModelString', 'Number1', 'Number2')
    collections = ('Pins/Pin', 'Shapes/Shape', 'Groups/pt', 'ModelBody/Line')
    rules = {}
    for owner in owners:
        state = owner+'/Enabled'
        if (not _PCB_CACHED_PART.fullmatch(owner) or left.get(state) != _PCB_DISABLED
                or right.get(state) != ('boolean', '', True)
                or any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in identity)):
            continue
        parts = after.select(owner)
        if len(parts) == 1 and parts[0].parent.child_count('Pattern') and not any(
                parts[0].select(collection) for collection in collections):
            rules[state] = PCB_XML_EMPTY_CACHED_SYMBOL_NOTICE
    return rules


def _same_clearance_owner(path, left, right):
    owner = path.removesuffix('/PlacementClearance')
    return all(left.get(owner+'/'+field) == right.get(owner+'/'+field)
               for field in ('@record', 'RefDes', 'HiddenId'))


def pcb_inherited_placement_clearance(left, right):
    return {path: _PCB_CLEARANCE_DEFAULT for path in right.keys() - left.keys()
            if right[path] == ('number', 'shared length', -1.) and _PCB_PLACEMENT_CLEARANCE.fullmatch(path)
            and _same_clearance_owner(path, left, right)}


def pcb_saved_projection_in_text(values, left, right, data, format, after):
    """Verify that text carries the defaults and grid values from the preceding DIP."""
    snapshot = {path for path, (rule, _) in values.items() if rule == _PCB_PREVIOUS_RULES}
    added = right.keys() - left.keys()
    observed = {path for path in added if path.startswith(_PCB_LAST_DRC+'/')}
    rules = {path: values[path][0] for path in added & (values.keys() - snapshot)
             if right[path] == values[path][1] and (values[path][0] != _PCB_CLEARANCE_DEFAULT
                                                   or _same_clearance_owner(path, left, right))}
    panel_record = _PCB_LAYER_PANEL+'/@record'
    if panel_record in rules and any(path.startswith(_PCB_LAYER_PANEL+'/') and path not in rules for path in added):
        del rules[panel_record]
    if format != 'dipxml':
        return rules
    bottom = {}
    for path in left.keys() & right.keys() & values.keys():
        if values[path][0] == PCB_PLACEMENT_ANGLE_GRID:
            angle = _PCB_PLACEMENT_ANGLE.fullmatch(path)
            if angle and _same_pcb_placement(angle, left, right) and right[path] == values[path][1]:
                rules[path] = PCB_PLACEMENT_ANGLE_GRID
            continue
        if values[path][0] != PCB_PAD_ANGLE_GRID or not _same_pcb_pad(path, left, right):
            continue
        expected = values[path][1]
        if (placement := _PCB_PAD_ANGLE.fullmatch(path)['placed']) is not None:
            owner = f'/Board[1]/Components[1]/Component[{placement}]'
            side = owner+'/BottomSide'
            if left.get(side) != right.get(side):
                continue
            if placement not in bottom:
                rows = after.select(owner)
                bottom[placement] = len(rows) == 1 and rows[0]['BottomSide']
            if bottom[placement]:
                expected = (*expected[:2], _reflected_angle(_reflected_angle(expected[2])))
        if right[path] == expected:
            rules[path] = PCB_PAD_ANGLE_GRID
    grid = {path for path in (left.keys() & right.keys() & values.keys())
            if values[path][0] in (_PCB_STACK_GRID, _PCB_CACHED_POINT_GRID, _PCB_RULE_GRID)}
    if not grid and (not snapshot or snapshot != observed):
        return rules
    try:
        units = LengthUnits(ET.fromstring(data).attrib['Units'])
    except (ET.ParseError, KeyError, ValueError):
        return rules

    def matches(path):
        saved, text = values[path][1], right[path]
        return text == saved or (saved[:2] == text[:2] == ('number', 'shared length')
                                 and units.to_shared(units.from_shared(saved[2])) == text[2])

    rules.update({path: values[path][0] for path in grid if matches(path)})
    if snapshot == observed and all(matches(path) for path in snapshot):
        rules.update(dict.fromkeys(snapshot, _PCB_PREVIOUS_RULES))
    return rules


def _wire_grid(value):
    return int(decimal_scale(value, 4).to_integral_value(rounding=ROUND_HALF_EVEN)) / 10_000


def viewport_scale_grid(left, right, *, family, destination, load_asc=None):
    original, saved = (facts.get('/Scale', ()) for facts in (left, right))
    if original[:2] not in (('number', '%'), ('number', 'percent')) or saved[:2] != original[:2] or original == saved:
        return {}
    previous, actual = original[2], saved[2]
    if destination == 'asc':
        if load_asc is None or not 0 < previous <= 100_000. or not actual > 0 or actual != _wire_grid(previous):
            return {}
        field = _asc_scalar(load_asc().root, 'Scale')
        if field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit != '%':
            return {}
        if not _number_equals(field.values[0], actual):
            return {}
    else:
        if destination not in ('dch', 'dip') or not 1 <= previous <= 100_000.:
            return {}
        # Two fractional places as percent are four fractional places as a ratio.
        ticks = int(decimal_scale(previous, 2).to_integral_value(rounding=ROUND_HALF_EVEN))
        if actual != (ticks / 10_000.) * 100.:
            return {}
    return {'/Scale': f'{family}-{destination}-viewport-scale-grid'}


def _reflected_angle(value):
    angle = math.fmod(-value, math.tau)
    return angle+math.tau if angle < 0 else angle


def _same_pcb_pad(path, left, right, *, ignore=()):
    owner = path.rsplit('/', 1)[0]+'/'
    return all(left.get(owner+name) == right.get(owner+name)
               for name in _PCB_PAD_IDENTITY_FIELDS if name not in ignore)


def pcb_pad_angle_grid(left, right):
    rules = {}
    for path in left.keys() & right.keys():
        a, b = left[path], right[path]
        if (a != b and a[:2] == b[:2] == ('number', 'radians') and _PCB_PAD_ANGLE.fullmatch(path)
                and _same_pcb_pad(path, left, right) and abs(a[2]) <= _BINARY_COORDINATE_LIMIT
                and b[2] == _wire_grid(a[2])):
            rules[path] = PCB_PAD_ANGLE_GRID
    return rules


def _same_pcb_placement(match, left, right):
    owner = match['owner'] + '/'
    fields = ['@record', 'RefDes', 'HiddenId', 'BottomSide', 'Flipped', 'HorizontalFlip']
    if side := match['side']:
        if label := match['label']:
            fields.append('Pattern[1]/Name' if label == 'Pattern' else label)
            marking = label+'_'+side
        else:
            field = f"UserFields[1]/UserField[{match['custom']}]/"
            fields.extend(field+name for name in ('@record', 'Name', 'Value', 'Type'))
            marking = field+side
        fields.extend(marking+choice for choice in ('Show', 'Align', 'Horz', 'Vert'))
    return all(left.get(owner+name) == right.get(owner+name) for name in fields)


def _binary_degree_angle(value):
    saved = _wire_grid(value)
    radians_per_degree = math.pi / 180
    degrees = abs(saved) / radians_per_degree
    whole = math.floor(degrees)
    return math.copysign(whole * radians_per_degree, saved) if degrees - whole < .001 else saved


def pcb_placement_angle_grid(left, right, *, binary=False):
    angle_after_save = _binary_degree_angle if binary else _wire_grid
    return {path: PCB_PLACEMENT_ANGLE_GRID for path in left.keys() & right.keys()
            if path.endswith('Angle') and (angle := _PCB_PLACEMENT_ANGLE.fullmatch(path)) is not None
            and left[path] != right[path] and left[path][:2] == right[path][:2] == ('number', 'radians')
            and _same_pcb_placement(angle, left, right) and abs(left[path][2]) <= _BINARY_COORDINATE_LIMIT
            and right[path][2] == angle_after_save(left[path][2])}


def pcb_board_text_angle_grid(before, left, right, *, geometric_defaults=None):
    """Verify the stored radian grid on the same board drawing."""
    if not hasattr(before, 'select'):
        return {}
    rules = {}
    radians = ('number', 'radians')
    blocked_geometry = None
    for path in left.keys() & right.keys():
        owner, _, field = path.rpartition('/')
        if field != 'TextAngle' or not re.fullmatch(_PCB_BOARD_SHAPE, owner):
            continue
        old, new = left[path], right[path]
        if (old[:2] != radians or new[:2] != radians or abs(old[2]) > _BINARY_COORDINATE_LIMIT
                or new[2] != _wire_grid(old[2])):
            continue
        identities = ('@record', 'Type', 'Layer', 'Group', 'Enabled')
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in identities):
            continue
        rows = before.select(owner)
        if len(rows) != 1 or not rows[0].select('TextLine/pt'):
            continue
        kind = rows[0]['Type']
        if kind == 6:
            rules[path] = PCB_BOARD_TEXT_ANGLE_GRID
        elif geometric_defaults is not None and kind in PCB_GEOMETRIC_DRAWINGS:
            if blocked_geometry is None:
                drawing_owner = re.compile(_PCB_BOARD_SHAPE + r'(?=/)')
                allowed_defaults = {_PCB_DIP_FIELD_DEFAULTS[name][2] for name in ('FontMono', 'PictureFlipped')}
                blocked_geometry = {
                    match[0] for key in left.keys() | right.keys()
                    if not key.endswith('/TextAngle') and left.get(key) != right.get(key)
                    and geometric_defaults.get(key) not in allowed_defaults
                    and (match := drawing_owner.match(key)) is not None
                }
            if owner not in blocked_geometry:
                rules[path] = PCB_BOARD_TEXT_ANGLE_GRID
    return rules


def _placement_quarter_turn(before, after):
    if before == after:
        return None
    canonical = _DCH_QUARTER_TURNS.get(before, before)
    if _DCH_QUARTER_TURNS.get(after, after) == canonical:
        return int(canonical // 90.)
    return None


def schematic_placement_angle_grid(left, right):
    """Account for exact quarter turns and their quantized DCH degree values."""
    rules = {}
    degrees = ('number', 'degrees')
    for path in left.keys() & right.keys():
        if (match := _PLACEMENT_ANGLE.fullmatch(path)) is None:
            continue
        a, b = left[path], right[path]
        owner = match['owner']
        if (a[:2] == b[:2] == degrees and _placement_quarter_turn(a[2], b[2]) is not None
                and all(left.get(owner+'/'+key) == right.get(owner+'/'+key)
                        for key in ('@record', 'RefDes', 'Sheet', 'PartNumber'))):
            rules[path] = _PLACEMENT_ANGLE_RULE
    return rules


def schematic_xml_base_name_projection(before, after, left, right, owners):
    rules = {}
    for owner in owners:
        path = owner+'/BaseName'
        if left.get(path) != _EMPTY_TEXT or path not in right:
            continue
        first, saved = (document.one(owner) for document in (before, after))
        label = first.get('Name')
        if label and saved.get('Name') == label and right[path] == ('text', '', label):
            rules[path] = SCHEMATIC_XML_BASE_NAME
    return rules


def schematic_inch_pin_length(before, left, right):
    """Verify the decimal inch length on the DCH and ASC length grid."""
    candidates = [path for path in left.keys() & right.keys() if _PLACED_PIN_LENGTH.fullmatch(path)]
    if not candidates or not hasattr(before, 'one') or not before.one('/Schematic/Settings')['UnitsINCH']:
        return {}
    units = LengthUnits('inch')
    shared_per_inch = Decimal(str(SHARED_PER_UNIT['inch']))
    rules = {}
    for path in candidates:
        a, b = left[path], right[path]
        if a[:2] != b[:2] or a[:2] != ('number', 'shared length'):
            continue
        old, saved = a[2], b[2]
        if old <= 0 or old == saved or math.nextafter(old, saved) != saved or _wire_grid(old) != saved:
            continue
        inch = units.from_shared(old)
        if units.to_shared(inch) != old or Decimal(str(inch)) * shared_per_inch != Decimal(str(saved)):
            continue
        pin = path.rsplit('/', 1)[0]
        part = _PLACED_PIN_LENGTH.fullmatch(path)['part']
        identity = [pin + '/' + name for name in ('@record', 'X', 'Y', 'Orientation', 'Name', 'StringNumber', 'Pad', 'Net')]
        identity += [part + '/' + name for name in ('@record', 'RefDes', 'Sheet', 'PartNumber')]
        if all(left.get(field) == right.get(field) for field in identity):
            rules[path] = 'schematic-inch-pin-length'
    return rules


def schematic_cached_pin_delays(left, right, reported):
    """Verify absence of a cached pin delay in a schematic DCH or ASC save."""
    return _cached_pin_delay_defaults(left, right, _SCHEMATIC_CACHED_DELAY, _SCHEMATIC_ZERO_CACHED_PIN_DELAY,
                                      CACHED_PIN_DELAY, reported)


def pcb_cached_pin_delays(left, right, destination, owners):
    """Compare only delay defaults and reported omissions on matching cached pins."""
    if destination == 'dipxml':
        return _cached_pin_delay_defaults(right, left, _PCB_CACHED_DELAY, PCB_XML_CACHED_PIN_DELAY_DEFAULT)
    loss = CACHED_PIN_DELAY if destination == 'dip' else PCB_ASC_CACHED_PIN_OPTIONS
    return _cached_pin_delay_defaults(left, right, _PCB_CACHED_DELAY, 'pcb-zero-cached-pin-delay',
                                      loss, owners.get(loss, ()))


def _cached_pin_delay_defaults(left, right, scope, zero_rule, loss_rule=None, reported=()):
    rules = {}
    for path in left.keys() - right.keys():
        value = left[path]
        if not path.endswith('/SignalDelay') or value[:2] != ('number', 'delay') or not (match := scope.fullmatch(path)):
            continue
        part, pin = match['part'], path.removesuffix('/SignalDelay')
        if value[2] == 0:
            rule = zero_rule
        elif loss_rule and pin in reported:
            rule = loss_rule
        else:
            continue
        identity = (*(part+'/'+field for field in _CACHED_PART_IDENTITY),
                    *(pin+'/'+field for field in _CACHED_PIN_IDENTITY))
        if any(left.get(field) != right.get(field) for field in identity):
            continue
        for field in ('X', 'Y', 'Length'):
            old, new = (facts.get(pin+'/'+field) for facts in (left, right))
            if old != new and not (loss_rule and old and new and old[:2] == new[:2] == ('number', 'shared length')
                                   and _wire_grid(old[2]) == new[2]):
                break
        else:
            rules[path] = rule
    return rules


def schematic_dch_empty_subfolder_indices(source, reference, after, left, right, input_delta):
    """Zero and minus one select no folder when all three catalogues are empty."""
    if input_delta is None or not hasattr(source, 'select') or any(
            document.select('/Schematic/CacheLib/Subfolders/Folder') for document in (source, reference, after)):
        return {}
    first, written = input_delta
    rules = {}
    for path in left.keys() & right.keys():
        if (left[path] != ('integer', '', 0) or right[path] != ('integer', '', -1)
                or path in first or path in written or not (match := _SCHEMATIC_CACHED_FOLDER.fullmatch(path))):
            continue
        part = match['part']
        identity = tuple(part+'/'+field for field in _CACHED_PART_IDENTITY)
        if all(left.get(field) == right.get(field) and first.get(field) == written.get(field) for field in identity):
            rules[path] = 'schematic-dch-empty-subfolder-index'
    return rules


def schematic_xml_empty_subfolder_indices(before, after, left, right, owners):
    """Verify a reported zero selector replaced by the absent XML default."""
    if not owners or any(document.select('/Schematic/CacheLib/Subfolders/Folder') for document in (before, after)):
        return {}
    rules = {}
    for owner in owners:
        path = owner+'/SubfolderIndex'
        if (left.get(path) == ('integer', '', 0) and right.get(path) == ('integer', '', -1)
                and _SCHEMATIC_CACHED_FOLDER.fullmatch(path)
                and all(left.get(owner+'/'+field) == right.get(owner+'/'+field) for field in _CACHED_PART_IDENTITY)):
            rules[path] = SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX
    return rules


def schematic_xml_empty_subfolder_fields(before, after, owners):
    """Follow an omitted zero into the same active definition in both XML saves."""
    trees = before, after
    if any(tree.metadata.get('source_version') != '4.3.0.5'
           or tree.select('/Source/Library/SubFolders/Item') for tree in trees):
        return {}
    caches = [tree.select('/Source/Schematic/DesignCache') for tree in trees]
    if any(len(cache) != 1 for cache in caches):
        return {}
    count, saved_count = (_xml_key(cache[0], 'Count') for cache in caches)
    if type(count) is not int or count != saved_count or count <= 0:
        return {}
    components = [tree.select('/Source/Library/Components/Component')[:count] for tree in trees]
    if any(len(rows) != count for rows in components):
        return {}
    rules = {}
    for owner in owners:
        match = _SCHEMATIC_CACHED_FOLDER.fullmatch(owner+'/SubfolderIndex')
        if match is None or match['table'] != 'Slots' or int(match['slot']) > count:
            continue
        first, last = (rows[int(match['slot'])-1].children('Part') for rows in components)
        unit = int(match['unit'])-1
        if len(first) != len(last) or unit >= len(first):
            continue
        old, new = first[unit], last[unit]
        fields = old.children('SubFolderIndex')
        if (len(fields) != 1 or _xml_key(old, 'SubFolderIndex') != 0 or new.children('SubFolderIndex')
                or _xml_contents(old, ('SubFolderIndex',)) != _xml_contents(new, ('SubFolderIndex',))):
            continue
        for suffix in ('', '/@0', '/@content'):
            rules[fields[0].path+suffix] = SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX
    return rules


def schematic_asc_placement_angle_grid(before, after):
    originals = {node.path: node for node in before.select(_PLACEMENTS)}
    rules = {}
    for new in after.select(_PLACEMENTS):
        old = originals.get(new.path)
        if old is None or len(old.values) != 2 or old.values != new.values:
            continue
        a, b = (_asc_scalar(part, 'Angle') for part in (old, new))
        if (a is None or b is None or a.values == b.values
                or any(field.arguments[0].unit or type(field.values[0]) not in (int, float, Decimal)
                       for field in (a, b))):
            continue
        values = tuple(float(field.values[0]) for field in (a, b))
        quarter = _placement_quarter_turn(*values)
        if quarter is None or not all(_number_equals(field.values[0], value) for field, value in zip((a, b), values)):
            continue
        if any(tuple(child.values for child in old.children(key)) != tuple(child.values for child in new.children(key))
               for key in ('Page', 'PartNumber')):
            continue
        orientations = tuple(_asc_scalar(part, 'Orientation') for part in (old, new))
        if all(field is not None and field.values == (quarter,) and not field.arguments[0].unit for field in orientations):
            rules[b.path+'/@0'] = _PLACEMENT_ANGLE_RULE
    return rules


def schematic_asc_vector_caption_fonts(before, after, left, right):
    """Account for an unused system font on a regenerated vector caption."""
    mode = '/Schematic/PartFontVector'
    for source in (before, after):
        fields = source.select(mode)
        if len(fields) != 1 or fields[0].values != ('Y',):
            return {}, {}

    rules, serialized = {}, {}
    originals = {part.path: part for part in before.select(_PLACEMENTS)}
    vector_caption = {'Enabled': ('Y',), 'MarkingGenerated': ('Y',), 'Type': (10,), 'VectorFont': ('Y',)}
    for part in after.select(_PLACEMENTS):
        old = originals.get(part.path)
        if old is None or len(part.values) != 2 or not part.values[1] or part.values != old.values:
            continue
        if any(tuple(child.values for child in old.children(key)) != tuple(child.values for child in part.children(key))
               for key in ('Page', 'PartNumber')):
            continue
        shapes = {shape.path: shape for shape in old.select('Shapes/Shape')}
        for shape in part.select('Shapes/Shape'):
            path = shape.path+'/FontName'
            if path not in left or path not in right or left[path] == right[path]:
                continue
            previous = shapes.get(shape.path)
            if previous is None or previous.values != shape.values:
                continue
            fields = (*vector_caption, 'FontType', 'Name', 'FontName')
            old_fields, new_fields = ({name: _asc_scalar(row, name) for name in fields} for row in (previous, shape))
            if any(field is None for side in (old_fields, new_fields) for field in side.values()):
                continue
            if any(old_fields[name].values != new_fields[name].values for name in fields if name != 'FontName'):
                continue
            if any(new_fields[name].values != value for name, value in vector_caption.items()):
                continue
            a, b = old_fields['FontName'], new_fields['FontName']
            if ((left[path], right[path]) == (('text', '', a.values[0]), ('text', '', b.values[0]))
                    and a.arguments[0].kind == b.arguments[0].kind == 'string'):
                rule = 'schematic-asc-vector-caption-font'
                rules[path] = rule
                serialized[b.path+'/@0'] = rule
    return rules, serialized


def _matching_asc_drawing_number(before, after, name):
    original, written = before.get(name, ()), after.get(name, ())
    if len(original) != 1 or len(written) != 1 or original[0].children() or written[0].children():
        return None
    old, new = original[0].arguments, written[0].arguments
    if len(new) == 1 and old == new and new[0].kind == 'number' and not new[0].unit:
        return new[0].value
    return None


def schematic_asc_inherited_pen_width(before, after):
    """Recognize the calculated display width on an inherited footprint pen."""
    scopes = (
        ('/Schematic/CacheLib/cl_Components/cl_Component/cl_Pattern/cl_Shapes', 'cl_'),
        ('/Schematic/Components/Part/Pattern/Shapes', ''),
    )
    rule = 'schematic-asc-inherited-pen-width'
    rules = {}
    for scope, prefix in scopes:
        original = {table.path: table for table in before.select(scope)}
        for table in after.select(scope):
            if (previous := original.get(table.path)) is None:
                continue
            if not prefix:
                original_pattern, saved_pattern = previous.parent, table.parent
                original_part, saved_part = original_pattern.parent, saved_pattern.parent
                if (original_pattern.values != saved_pattern.values or original_part.values != saved_part.values
                        or original_part.scalar('HiddenId') != saved_part.scalar('HiddenId')):
                    continue
            old = asc_flat_shapes(previous, prefix+'Shape')
            new = asc_flat_shapes(table, prefix+'Shape')
            if len(old) != len(new):
                continue
            for (reference, reference_fields), (saved, saved_fields) in zip(old, new):
                a, b = reference.arguments, saved.arguments
                if (len(a) != 18 or len(b) != 18 or a[:16] != b[:16] or a[17:] != b[17:]
                        or a[16].value == b[16].value
                        or any(v.kind != 'number' or v.unit or v.value < 0 for v in (a[16], b[16]))):
                    continue
                width = _matching_asc_drawing_number(reference_fields, saved_fields, prefix+'Width')
                layer = _matching_asc_drawing_number(reference_fields, saved_fields, prefix+'Layer')
                if width is not None and width < 0 and type(layer) is int:
                    rules[saved.path + '/@16'] = rule
    return rules


def _pcb_asc_pads(document, table, cached):
    sections = document.select(table)
    if len(sections) != 1:
        return ()
    prefix = 'cl_' if cached else ''
    return tuple(row for row in sections[0].children(prefix+'Pad')[1:-1]
                 if (key := _asc_scalar(row, prefix+'Number')) is not None
                 and type(key.values[0]) is int and key.values[0] >= 0
                 and (not cached or row.values[:1] == key.values))


def pcb_asc_pad_angle_precision(before, after, left, right, input_delta):
    """Measure the canonical three-place ASC angle against the retained input."""
    source, output = input_delta
    radians = ('number', 'radians')
    modeled, serialized, tables = {}, {}, {}
    for path in left.keys() & right.keys():
        first, saved = left[path], right[path]
        if (first == saved or first[:2] != radians or saved[:2] != radians
                or (pad := _PCB_PAD_ANGLE.fullmatch(path)) is None):
            continue
        angle = source.get(path, None if path in output else saved)
        if (angle is None or angle[:2] != radians or not _same_pcb_pad(path, left, right)
                or not _same_pcb_pad(path, source, output)
                or abs(angle[2]) > _BINARY_COORDINATE_LIMIT):
            continue
        canonical = int(decimal_scale(angle[2], 3).to_integral_value(rounding=ROUND_HALF_EVEN)) / 1_000
        if first[2] != canonical or saved[2] != _wire_grid(angle[2]):
            continue
        cached = pad['slot'] is not None
        if cached and pad['definition'] != '1':
            continue
        if cached:
            scope = f"/Board/CacheLib/cl_Components/cl_Component[{pad['slot']}]/cl_Pattern/cl_Pads"
        else:
            scope = f"/Board/Components/Component[{pad['placed']}]/Pads"
        if scope not in tables:
            tables[scope] = tuple(_pcb_asc_pads(document, scope, cached) for document in (before, after))
        old, new = tables[scope]
        index = int(pad['pad']) - 1
        if not 0 <= index < min(len(old), len(new)):
            continue
        earlier, later = old[index], new[index]
        if len(earlier.values) < 3 or earlier.values[1:3] != later.values[1:3]:
            continue
        field = 'cl_PadAngle' if cached else 'Angle'
        a, b = (_asc_scalar(row[index], field) for row in (old, new))
        if (a is None or b is None or not _number_equals(a.values[0], canonical)
                or not _number_equals(b.values[0], saved[2])):
            continue
        modeled[path] = PCB_ASC_PAD_ANGLE_PRECISION
        if a.path == b.path and earlier.values[0] == later.values[0]:
            serialized[b.path+'/@0'] = PCB_ASC_PAD_ANGLE_PRECISION
    return modeled, serialized


def _pcb_asc_pad_sizes(pair, owner, cached, member, left, right, input_delta, verified, *, measure):
    fields = {}
    for name in ('PadWidth', 'PadHeight'):
        field = name+('_New' if member else '')
        path = owner+'/'+field
        tag = ('cl_' if cached else '')+name
        if any(len(row.children(tag)) > 1 for row in pair):
            return None
        a, b = (_asc_scalar(row, tag) for row in pair)
        if ((a is None and b is None or a is not None and b is not None and a.values == b.values)
                and _pcb_owner_unchanged(left, right, input_delta, owner, (field,))):
            continue
        if verified.get(path) == _PCB_ASC_PAD_SIZE_PRECISION:
            continue
        if (not measure or a is None or b is None or a.path != b.path
                or not _pcb_asc_printed_length(path, a.arguments[0], b.arguments[0], left, right, input_delta,
                                               positive=True, generated_grid=True, allow_equal=True)):
            return None
        if left.get(path) != right.get(path):
            fields[path] = b.path+'/@0'
    return fields


def _pcb_asc_independent_via_size_pair(components, pads, styles):
    keys = tuple(_asc_scalar(row, 'ViaStyle') for row in components)
    if (None in keys or any(key.arguments[0].unit or type(key.values[0]) is not int for key in keys)
            or keys[0].values != keys[1].values or any(row.scalar('Type') != 16 for row in components)):
        return False
    style_pair = styles.get(keys[0].values[0])
    if style_pair is None:
        return False
    for component, pad, style in zip(components, pads, style_pair, strict=True):
        selected = _pcb_asc_static_via_pad(component, style[2], style[3])
        if style[1] != 'Y' or selected is None or selected.path != pad.path:
            return False
    fields = ('PadHole', 'PadHoleH', 'NetNumber', 'Group', 'TopMask_State', 'BotMask_State',
              'TopPaste_State', 'BotPaste_State', 'CustomSwell', 'CustomShrink')
    for name in fields:
        first, last = (_asc_scalar(row, name) for row in pads)
        if name in ('NetNumber', 'Group') and all(not row.children(name) for row in pads):
            continue
        if (first is None or last is None or first.values != last.values
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (first, last))):
            return False
    return all(flag is not None and flag.values == ('N',) and not flag.arguments[0].unit
               for flag in (_asc_scalar(row, 'Standard') for row in pads))


def _pcb_asc_pad_owner_pairs(before, after, matches, left, right, input_delta, *, verified, measure_sizes=False,
                            independent_vias=()):
    """Resolve paired ASC pad rows and defaults to their unchanged owners."""
    source, output = input_delta

    @cache
    def patterns(scope, cached):
        rows = [tree.select(scope) for tree in (before, after)]
        if any(len(side) != 1 for side in rows):
            return ()
        a, b = (side[0] for side in rows)
        if cached:
            parts = [tuple(part.values for part in row.children('cl_Part')) for row in (a, b)]
            if parts[0] != parts[1] or any(len(row.children('cl_Pattern')) != 1 for row in (a, b)):
                return ()
            a, b = (row.child('cl_Pattern') for row in (a, b))
        fields = tuple(('cl_' if cached else '')+field for field in ('Type', 'PadShape', 'SurfacePad'))
        if not cached:
            fields += ('Pattern', 'BottomSide')
        return (a, b) if a.values == b.values and all(a.scalar(field) == b.scalar(field) for field in fields) else ()

    @cache
    def pads(scope, cached):
        return tuple(_pcb_asc_pads(tree, scope, cached) for tree in (before, after))

    @cache
    def via_styles():
        layouts = tuple(_pcb_asc_via_styles(tree) for tree in (before, after))
        return {key: (old.values, new.values) for key, old, new in _matching_asc_via_style_rows(before, after, layouts)}

    for match in matches:
        owner = match['pattern']
        cached = match['slot'] is not None
        if cached:
            if match['definition'] != '1':
                continue
            scope = f"/Board/CacheLib/cl_Components/cl_Component[{match['slot']}]"
        else:
            scope = owner.removesuffix('/Pattern[1]')
            if not _pcb_owner_unchanged(left, right, input_delta, scope, ('@record', 'Name', 'RefDes', 'Type', 'BottomSide', 'Group')):
                continue
        pair = patterns(scope, cached)
        if not pair or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Name', 'Type', 'PatternOrientation')):
            continue
        sizes = _pcb_asc_pad_sizes(pair, owner, cached, False, left, right, input_delta, verified, measure=measure_sizes)
        if sizes is None:
            continue
        if match['pad'] is not None:
            pad = f"{owner}/Pads[1]/Pad[{match['pad']}]"
            first, last = pads(pair[1].path+('/cl_Pads' if cached else '/Pads'), cached)
            index = int(match['pad']) - 1
            if len(first) != len(last) or not 0 <= index < len(first):
                continue
            a, b = first[index], last[index]
            key = 'cl_Number' if cached else 'Number'
            if (len(a.values) < 3 or a.values[:3] != b.values[:3] or a.scalar(key) != b.scalar(key)
                    or not _same_pcb_pad(pad+'/PadShape_New', left, right)
                    or not _same_pcb_pad(pad+'/PadShape_New', source, output)):
                continue
            independent_via = (pad in independent_vias and not cached
                               and _pcb_asc_independent_via_size_pair(pair, (a, b), via_styles()))
            pair = a, b
            geometry = ('PadHoleType', 'PadShape_X', 'PadShape_Y', 'Sided', 'DirectNet')
            if independent_via and left.get(pad+'/Standard') == right.get(pad+'/Standard'):
                geometry += ('Net',)
            else:
                geometry += ('Standard',)
            sizes = _pcb_asc_pad_sizes(pair, pad, cached, True, left, right, input_delta, verified, measure=measure_sizes)
            if sizes is None:
                continue
        else:
            pad = owner
            geometry = ('PadShape', 'SurfacePad', 'PadHoleType', 'PadShape_X', 'PadShape_Y')
        if (not _pcb_owner_unchanged(left, right, input_delta, pad, geometry)
                or (verified.get(pad+'/PadAngle') != PCB_ASC_PAD_ANGLE_PRECISION
                    and not _pcb_owner_unchanged(left, right, input_delta, pad, ('PadAngle',)))):
            continue
        yield pad, pair, cached, sizes


def pcb_asc_pad_size_precision(before, after, left, right, input_delta, *, verified, independent_vias=()):
    """Verify explicit positive pad sizes on the legacy ASC print grid."""
    matches = {}
    for path in left.keys() & right.keys():
        if (left[path] == right[path] or (match := _PCB_PAD_SIZE.fullmatch(path)) is None
                or bool(match['pad']) != match['field'].endswith('_New')):
            continue
        matches[path.rsplit('/', 1)[0]] = match

    modeled, serialized = {}, {}
    for _, _, _, sizes in _pcb_asc_pad_owner_pairs(
            before, after, matches.values(), left, right, input_delta, verified=verified, measure_sizes=True,
            independent_vias=independent_vias):
        for path, wire in sizes.items():
            modeled[path] = serialized[wire] = _PCB_ASC_PAD_SIZE_PRECISION
    return modeled, serialized


def pcb_asc_round_drill_precision(before, after, left, right, input_delta, *, verified):
    """Verify a round through-hole drill on a placed pad or its footprint default."""
    matches = [match for path in left.keys() & right.keys()
               if path.endswith('/PadHole') and left[path] != right[path]
               and (match := _PCB_ASC_ROUND_DRILL.fullmatch(path)) is not None and match['placed'] is not None]
    modeled, serialized = {}, {}
    for owner, pair, _, _ in _pcb_asc_pad_owner_pairs(
            before, after, matches, left, right, input_delta, verified=verified):
        placed_pad = pair[0].kind == 'Pad'
        components = tuple(row.parent.parent for row in pair) if placed_pad else pair
        if (any(row.scalar('Type') in (15, 16) for row in components)
                or any(row.scalar('SurfacePad') != 'N' or row.scalar('PadHoleType') != 0 or row.scalar('PadHoleH') != 0
                       for row in pair)):
            continue
        a, b = (_asc_scalar(row, 'PadHole') for row in pair)
        if a is None or b is None:
            continue
        path = owner+'/PadHole'
        if (not _pcb_owner_unchanged(left, right, input_delta, owner, ('PadHoleH',))
                or not _pcb_asc_printed_length(path, a.arguments[0], b.arguments[0], left, right, input_delta,
                                               positive=True, generated_grid=True)):
            continue
        if placed_pad and any(row.scalar('Standard') == 'Y' and component.scalar('PadHole') != token.values[0]
                              for row, component, token in zip(pair, components, (a, b), strict=True)):
            continue
        modeled[path] = _PCB_ASC_ROUND_DRILL_PRINT
        if a.path == b.path:
            serialized[b.path+'/@0'] = _PCB_ASC_ROUND_DRILL_PRINT
    return modeled, serialized


def pcb_asc_pad_corner_precision(before, after, left, right, input_delta, *, verified):
    """Verify the legacy three-place percentage on a retained pad or default."""
    percent = ('number', 'percent')
    source, output = input_delta
    matches = []
    for path in left.keys() & right.keys():
        old, new = left[path], right[path]
        if (old != new and old[:2] == new[:2] == percent and (match := _PCB_PAD_CORNER.fullmatch(path)) is not None
                and source.get(path, None if path in output else new) == new):
            matches.append(match)

    modeled, serialized = {}, {}
    for pad, pair, cached, _ in _pcb_asc_pad_owner_pairs(before, after, matches, left, right, input_delta, verified=verified):
        path = pad+'/PadCorner'
        raw_a, raw_b = (_asc_scalar(row, 'cl_PadCorner' if cached else 'PadCorner') for row in pair)
        if raw_a is None or raw_b is None or raw_a.path != raw_b.path:
            continue
        a, b = raw_a.arguments[0], raw_b.arguments[0]
        if (any(atom.kind != 'number' or atom.unit or not 0 < atom.value < 100 for atom in (a, b))
                or not _number_equals(a.value, left[path][2]) or not _number_equals(b.value, right[path][2])):
            continue
        printed, retained = (Fraction(atom.value) for atom in (a, b))
        if (printed*1000).denominator == 1 and 2000*abs(printed-retained) <= 1:
            modeled[path] = serialized[raw_b.path+'/@0'] = _PCB_ASC_PAD_CORNER_PRECISION
    return modeled, serialized


def pcb_asc_clearance_precision(before, after, left, right, input_delta):
    """Verify a canonical ASC matrix cell against the saved input length."""
    scope = '/Board/Settings/DRC_LayClearances/DRC_LayClearance'
    old, new = (tree.select(scope) for tree in (before, after))
    source, output = input_delta
    all_layers = _PCB_BOARD+'/DRC[1]/AllLayers'
    if (not old or len(old) != len(new) or left.get(all_layers) != right.get(all_layers)
            or source.get(all_layers) != output.get(all_layers)):
        return {}, {}

    length = ('number', 'shared length')
    modeled, serialized = {}, {}
    for path in left.keys() & right.keys():
        candidate = _PCB_ASC_CLEARANCE_ROW.fullmatch(path)
        if candidate is None or (cell := _PCB_ASC_CLEARANCE_CELLS.get(candidate['field'])) is None:
            continue
        canonical, generated = left[path], right[path]
        authored = source.get(path, None if path in output else generated)
        if canonical[:2] != length or authored != generated or generated[:2] != length:
            continue
        retained, printed = generated[2], canonical[2]
        # A rounded value must keep its sign and cannot introduce the inherited selector.
        if (retained == printed or printed in (0, -1) or (retained < 0) != (printed < 0)
                or printed != float(format(retained, '.3f'))):
            continue
        owner = candidate['owner']+'/Layer'
        if left.get(owner) != right.get(owner) or source.get(owner) != output.get(owner):
            continue
        slot = int(candidate['row']) - 1
        if slot >= len(old):
            continue
        line, column = cell
        lines = tuple(matrix[slot].children('pt') for matrix in (old, new))
        if any(len(rows) != len(_PCB_ASC_CLEARANCE_AXES)-1 for rows in lines):
            continue
        a, b = (rows[line] for rows in lines)
        if any(row.children() or len(row.arguments) != len(_PCB_ASC_CLEARANCE_AXES)
               or row.arguments[column].unit for row in (a, b)):
            continue
        if not _number_equals(a.values[column], printed) or not _number_equals(b.values[column], retained):
            continue
        modeled[path] = _PCB_ASC_CLEARANCE_PRECISION
        serialized[b.path+f'/@{column}'] = _PCB_ASC_CLEARANCE_PRECISION
    return modeled, serialized


def pcb_asc_unused_clearance_cells(before, after):
    """Account for observed padding below the diagonal of the PCB DRC matrix."""
    scope = '/Board/Settings/DRC_LayClearances/DRC_LayClearance'
    old, new = (tree.select(scope) for tree in (before, after))
    if not old or len(old) != len(new):
        return {}
    settings = tuple(tree.select('/Board/Settings') for tree in (before, after))
    if any(len(rows) != 1 for rows in settings) or settings[0][0].scalar('DRC_AllLayers') != settings[1][0].scalar('DRC_AllLayers'):
        return {}
    layers = tuple(tuple((row.values, row.scalar('Number')) for row in tree.select('/Board/Layers/Name'))
                   for tree in (before, after))
    if layers[0] != layers[1]:
        return {}

    size = len(_PCB_ASC_CLEARANCE_AXES)
    rules = {}
    for first, last in zip(old, new, strict=True):
        earlier, saved = (row.children('pt') for row in (first, last))
        if any(len(rows) != size-1 or any(row.children() or len(row.arguments) != size for row in rows)
               for rows in (earlier, saved)):
            continue
        for line, (a, b) in enumerate(zip(earlier, saved, strict=True)):
            for col in range(line):
                old_cell, new_cell = a.arguments[col], b.arguments[col]
                if (all(cell.kind == 'number' and not cell.unit for cell in (old_cell, new_cell))
                        and {old_cell.value, new_cell.value} == {0, -1}):
                    rules[b.path+f'/@{col}'] = 'pcb-asc-unused-clearance-matrix-cells'
    return rules


def _asc_class_clearance_cells(tree, class_count, layer_count):
    matrices = tree.select('/Board/CTC_Cells')
    if len(matrices) != 1 or len(matrices[0].arguments) != 1:
        return {}
    matrix, = matrices
    size, = matrix.values
    rows = matrix.children('Cell')
    if type(size) is not int or not 1 <= size <= class_count or len(rows) != size*size:
        return {}
    if len(matrix.items) != len(rows)+1:
        return {}
    cells = {}
    for row in rows:
        if len(row.arguments) != 3:
            return {}
        first, second, uniform = row.values
        if (any(type(index) is not int or not 0 <= index < size for index in (first, second))
                or uniform not in ('Y', 'N') or (first, second) in cells):
            return {}
        values = row.children('pt')
        if (len(row.items) != 3+len(values) or (len(values) != 1 if uniform == 'Y' else len(values) > layer_count)
                or any(len(value.items) != 1 or len(value.arguments) != 1
                       or value.arguments[0].kind != 'number' or value.arguments[0].unit for value in values)):
            return {}
        cells[first, second] = row, (uniform, tuple(value.values[0] for value in values))
    return cells


def pcb_asc_mirrored_class_clearances(before, after):
    """Find unused upper cells rebuilt from unchanged lower clearance rules."""
    for path in ('/Source', '/Units', '/Board/ClassToClass'):
        values = [tuple(row.values for row in tree.select(path)) for tree in (before, after)]
        if len(values[0]) != 1 or values[0] != values[1]:
            return ()
    classes = [tuple(row.values for row in tree.select('/Board/NetClasses/NetClass')) for tree in (before, after)]
    layers = [tuple((row.values, row.scalar('Number')) for row in tree.select('/Board/Layers/Name'))
              for tree in (before, after)]
    if classes[0] != classes[1] or len(set(classes[0])) != len(classes[0]) or layers[0] != layers[1]:
        return ()
    old, saved = (_asc_class_clearance_cells(tree, len(classes[0]), len(layers[0])) for tree in (before, after))
    if tuple(old) != tuple(saved) or any(
            old[pair][1] != saved[pair][1] for pair in old if pair[0] >= pair[1]):
        return ()
    mirrored = []
    for (first, second), (row, values) in old.items():
        if first >= second:
            continue
        written, declaration = saved[first, second]
        if (values != declaration and all(value == -1 for value in values[1])
                and declaration == saved[second, first][1]):
            mirrored.append((row, written))
    return tuple(mirrored)


_PCB_COPPER_POURS = _PCB_BOARD+'/CopperPours[1]/'
_PCB_ASC_FILL_PRECISION = 'pcb-asc-copper-fill-precision'
_PCB_ASC_POUR_OUTLINE_PRECISION = 'pcb-asc-copper-pour-outline-precision'
_PCB_XML_BOARD_OUTLINE_PRECISION = 'pcb-xml-board-outline-precision'
_PCB_XML_POUR_OUTLINE_PRECISION = 'pcb-xml-copper-pour-outline-precision'
_PCB_XML_POUR_OUTLINE_UNITS = 'pcb-xml-copper-pour-outline-units'
_PCB_XML_OUTLINE_PLACES = {'4.3.0.5': {'mm': 4, 'mil': 4}, '5.3.5.1': {'mm': 5, 'mil': 4, 'inch': 6}}
_PCB_POUR_FIELD = re.compile(rf'(?P<pour>{re.escape(_PCB_COPPER_POURS)}CopperPour\[\d+\])/(?P<field>.+)')
_PCB_POUR_POINT = re.compile(r'Points\[1\]/pt\[\d+\]/[XY]')
_PCB_POUR_IDENTITY = ('@record', 'Layer', 'Net', 'Enabled', 'Poured')
PCB_XML_FILL_RECALCULATION = 'pour-fill-recalculation'
PCB_DIP_FILL_UNAVAILABLE = 'pour-fill-unavailable'
_PCB_ASC_LEGACY_REGIONS = 'pcb-asc-legacy-pour-region-reconstruction'
_PCB_ASC_FILL_LINES = (('Lines', ('X1', 'Y1', 'X2', 'Y2')),
                       ('SpokeLine', ('X1', 'Y1', 'X2', 'Y2', 'Width')))
_PCB_ASC_LENGTH_STEP = Fraction(1, 1000)
_PCB_DRC_SIZE_RULE = 'pcb-drc-size-limit-print'
_PCB_DRC_SIZE_FIELDS = ('MinTrace', 'MinDrill', 'MinRing', 'MaxRing', 'MaxPlatedHole', 'MaxNonPlatedHole')
_PCB_DRC_SIZE_OWNER = _PCB_BOARD+'/DRC[1]/LaySizes[1]/LaySize[1]'
_PCB_ASC_PLACEMENT_ANGLE_PATH = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/Angle')
_PCB_ASC_PLACEMENT_ANGLE_PRECISION = 'pcb-asc-placement-angle-precision'
_PCB_ASC_NET_RULE_PRECISION = 'pcb-asc-net-rule-precision'
_PCB_ASC_CLASS_RULE_PRECISION = 'pcb-asc-net-class-rule-precision'
_PCB_ASC_CLASS_RULE_PATH = re.compile(rf'{_PCB_CLASS_PROPERTY}/(?:Width|Clearance)')
_PCB_ASC_TRACE_PRECISION = 'pcb-asc-trace-geometry-precision'
_PCB_ASC_PHASE_PRECISION = 'pcb-asc-trace-phase-precision'
_PCB_ASC_TEARDROP_PRECISION = 'pcb-asc-teardrop-geometry-precision'
PCB_TRACE_POINT_DEFAULTS = {'Arc': ('boolean', '', False), 'Jumper': ('integer', '', 0),
                            'Selected': ('boolean', '', False)}
PCB_XML_TRACE_SHIELD_VALUE = ('integer', '', -1)
PCB_XML_TRACE_SHIELD_RULE = 'pcb-xml-unassigned-trace-shield'
PCB_XML_TRACE_SHIELD_PROFILES = ('4.9.5.0', '5.3.5.1')
_PCB_XML_ROUTE_DEFAULTS = 'pcb-dipxml-trace-defaults'
_PCB_TRACE_POINT = re.compile(
    rf'(?P<trace>(?:(?P<net>{_PCB_NET_PATH})/Traces\[1\]/Trace\[\d+\]'
    rf'|(?P<pair>{_PCB_PAIR_PATH})/(?:PosSeparateTraces\[1\]/PosTrace|NegSeparateTraces\[1\]/NegTrace)\[\d+\]))'
    r'/Points\[1\]/Point\[\d+\]'
)


def _pcb_asc_printed_length(path, old, new, left, right, input_delta, *, positive=False, generated_grid=False,
                            allow_equal=False):
    length = ('number', 'shared length')
    source, output = input_delta
    canonical, generated = left.get(path), right.get(path)
    if allow_equal and path not in left and path not in right:
        canonical = generated = output.get(path)
    if (canonical is None or generated is None or (canonical == generated and not allow_equal)
            or canonical[:2] != length or generated[:2] != length):
        return False
    authored = source.get(path, None if path in output else generated)
    if authored is None or authored[:2] != length:
        return False
    if (authored != generated and (not generated_grid or not math.isfinite(authored[2])
                                  or abs(authored[2]) > _BINARY_COORDINATE_LIMIT
                                  or generated[2] != _wire_grid(authored[2]))):
        return False
    if (any(atom.kind != 'number' or atom.unit for atom in (old, new))
            or not _number_equals(old.value, canonical[2]) or not _number_equals(new.value, generated[2])):
        return False
    printed = Fraction(old.value)
    retained = Fraction(str(authored[2])) if authored != generated else Fraction(new.value)
    return ((not positive or (printed > 0 and retained > 0))
            and (printed/_PCB_ASC_LENGTH_STEP).denominator == 1
            and 2*abs(printed-retained) <= _PCB_ASC_LENGTH_STEP)


def _pcb_asc_printed_angle(path, original, written, left, right, input_delta):
    old, new = left.get(path), right.get(path)
    angle = ('number', 'angle')
    if (old is None or new is None or old[:2] != angle or new[:2] != angle
            or any(atom.kind != 'number' or atom.unit for atom in (original, written))):
        return False
    source, output = input_delta
    printed, retained = (Fraction(atom.value) for atom in (original, written))
    return (source.get(path, None if path in output else new) == new
            and float(printed) == old[2] and float(retained) == new[2]
            and (printed*1000).denominator == 1 and 2000*abs(printed-retained) < 1)


def _pcb_asc_pour_pairs(before, after, left, right, input_delta):
    scope = '/Board/CopperPours/CopperPour'
    old, new = (tuple(row for row in tree.select(scope) if row.scalar('Enabled', 'Y') == 'Y')
                for tree in (before, after))
    if len(old) != len(new):
        return
    source, output = input_delta
    identity = ('OldNumber', 'Layer', 'NetNumber', 'Poured')
    for index, (first, last) in enumerate(zip(old, new), 1):
        if first.scalar('Poured') != 'Y' or any(first.scalar(name) != last.scalar(name) for name in identity):
            continue
        pour = f'{_PCB_COPPER_POURS}CopperPour[{index}]'
        if all(left.get(p) == right.get(p) and source.get(p) == output.get(p)
               for p in (pour+field for field in ('/@record', '/Layer', '/Net', '/Poured'))):
            yield pour, first, last


def _pcb_asc_paired_rows(first, second, kind):
    if first is None or second is None:
        return ()
    old, new = (node.children(kind) for node in (first, second))
    return zip(old, new) if len(old) == len(new) else ()


def _pcb_asc_net_pairs(before, after):
    old, new = (tree.select('/Board/Nets/Net') for tree in (before, after))
    if len(old) == len(new):
        for index, (first, last) in enumerate(zip(old, new), 1):
            if first.values == last.values and first.scalar('Number') == last.scalar('Number'):
                yield index, first, last


def _pcb_owner_unchanged(left, right, input_delta, owner, fields):
    source, output = input_delta
    return all(left.get(path) == right.get(path) and source.get(path) == output.get(path)
               for path in (owner+'/'+name for name in fields))


def pcb_asc_net_rule_precision(before, after, left, right, input_delta, *, actual):
    """Verify the written routing copies against the same net's current rules."""
    if not hasattr(actual, 'select'):
        return {}, {}

    nets = actual.select('/Board/Nets/Net')
    source, output = input_delta
    length = ('number', 'shared length')
    modeled, serialized = {}, {}
    for index, first, last in _pcb_asc_net_pairs(before, after):
        if index > len(nets) or len(first.values) != 1 or nets[index-1]['Name'] != first.values[0]:
            continue
        owner = nets[index-1].path
        if (first.scalar('NetClass') != last.scalar('NetClass')
                or not _pcb_owner_unchanged(left, right, input_delta, owner,
                                            ('@record', 'Name', 'Number', 'Class', 'Enabled', 'RouteMode'))):
            continue
        for field in ('Width', 'Clearance'):
            path = owner+'/'+field
            a, b = (_asc_scalar(net, field) for net in (first, last))
            if a is None or b is None or a.path != b.path or a.values == b.values:
                continue
            printed, written = a.arguments[0], b.arguments[0]
            value = nets[index-1].get(field)
            if (value is None or value <= 0 or source.get(path, None if path in output else (*length, value)) != (*length, value)
                    or any(atom.kind != 'number' or atom.unit for atom in (printed, written))
                    or not _number_equals(written.value, value)):
                continue
            shown, stored = (Fraction(atom.value) for atom in (printed, written))
            if shown <= 0 or (shown/_PCB_ASC_LENGTH_STEP).denominator != 1 or 2*abs(shown-stored) > _PCB_ASC_LENGTH_STEP:
                continue
            serialized[b.path+'/@0'] = _PCB_ASC_NET_RULE_PRECISION
            if left.get(path) == (*length, float(shown)) and right.get(path) == (*length, value):
                modeled[path] = _PCB_ASC_NET_RULE_PRECISION
    return modeled, serialized


def pcb_asc_drc_size_limit_print(before, after, left, right, input_delta):
    """Verify the older ASC print of the single all-layer DRC size row."""
    scope = '/Board/Settings'
    active = tuple(tree.select(scope) for tree in (before, after))
    if (any(len(rows) != 1 for rows in active)
            or any(rows[0].scalar('DRC_AllLayers') != 'Y' for rows in active)
            or not _pcb_owner_unchanged(left, right, input_delta, _PCB_DRC_SIZE_OWNER, ('@record', 'Layer'))
            or not _pcb_owner_unchanged(left, right, input_delta, _PCB_BOARD+'/DRC[1]', ('AllLayers', 'CheckSize'))):
        return {}, {}
    sizes = tuple(tree.select(scope+'/DRC_LaySizes/DRC_LaySize') for tree in (before, after))
    if any(len(rows) != 1 or rows[0].children() or len(rows[0].arguments) != len(_PCB_DRC_SIZE_FIELDS)
           for rows in sizes):
        return {}, {}

    (old,), (new,) = sizes
    modeled, serialized = {}, {}
    for column, field in enumerate(_PCB_DRC_SIZE_FIELDS):
        path = _PCB_DRC_SIZE_OWNER+'/'+field
        first, saved = old.arguments[column], new.arguments[column]
        if (_pcb_asc_printed_length(path, first, saved, left, right, input_delta, positive=True)
                and 2*abs(Fraction(first.value)-Fraction(saved.value)) < _PCB_ASC_LENGTH_STEP):
            modeled[path] = _PCB_DRC_SIZE_RULE
            serialized[new.path+f'/@{column}'] = _PCB_DRC_SIZE_RULE
    return modeled, serialized


def pcb_asc_class_rule_precision(before, after, left, right, input_delta):
    """Verify three-place printing of positive all-layer net-class rules."""
    changed = {path for path in left.keys() & right.keys() if _PCB_ASC_CLASS_RULE_PATH.fullmatch(path)}
    if not changed:
        return {}, {}
    scope = '/Board/NetClasses/NetClass'
    older, newer = (tree.select(scope) for tree in (before, after))
    if len(older) != len(newer):
        return {}, {}
    modeled, serialized = {}, {}
    for index, (first, last) in enumerate(zip(older, newer, strict=True), 1):
        owner = f'{_PCB_BOARD}/NetClasses[1]/NetClass[{index}]'
        if (len(first.values) != 1 or first.values != last.values
                or any(row.scalar('AllLayers') != 'Y' for row in (first, last))
                or not _pcb_owner_unchanged(left, right, input_delta, owner,
                                            ('@record', 'Name', 'HiddenID', 'AllLayers', 'Type'))):
            continue
        old, saved = (row.select('LayProperties/LayProperty') for row in (first, last))
        target = owner+'/LayProperties[1]/LayProperty[1]'
        if (not old or len(saved) != 1
                or not _pcb_owner_unchanged(left, right, input_delta, target, ('@record', 'Layer'))):
            continue
        for field in ('Width', 'Clearance'):
            path = target+'/'+field
            if path not in changed:
                continue
            a, b = (_asc_scalar(row[0], field) for row in (old, saved))
            if (a is None or b is None or a.path != b.path
                    or not _pcb_asc_printed_length(path, a.arguments[0], b.arguments[0],
                                                   left, right, input_delta, positive=True)):
                continue
            modeled[path] = _PCB_ASC_CLASS_RULE_PRECISION
            serialized[b.path+'/@0'] = _PCB_ASC_CLASS_RULE_PRECISION
    return modeled, serialized


def pcb_trace_point_defaults(left, right, source, destination, *, units=None, verified_geometry=()):
    """Account for explicit inactive flags and their absent DIPXML spelling."""
    if 'dipxml' not in (source, destination):
        return {}
    candidates = defaultdict(list)
    for explicit, omitted in ((left, right), (right, left)):
        for path, fact in explicit.items():
            if path in omitted:
                continue
            owner, _, field = path.rpartition('/')
            if fact == PCB_TRACE_POINT_DEFAULTS.get(field):
                if _PCB_TRACE_POINT.fullmatch(owner):
                    candidates[owner].append((path, _PCB_XML_ROUTE_DEFAULTS))
            elif field == 'ShieldGroup' and fact == PCB_XML_TRACE_SHIELD_VALUE:
                if (route := _PCB_TRACE_POINT.fullmatch(owner)) is not None and route['net'] is not None:
                    candidates[owner].append((path, PCB_XML_TRACE_SHIELD_RULE))

    scale = LengthUnits(units) if units is not None else None
    result = {}
    for point, paths in candidates.items():
        match = _PCB_TRACE_POINT.fullmatch(point)
        scopes = ((match['trace'], ('@record', 'Target1', 'Target2', 'Group', 'NetTrace')),
                  (point, ('@record', 'Layer', 'Via', 'PairTarget')))
        if match['net'] is not None:
            scopes += ((match['net'], ('@record', 'Name', 'Number')),)
        else:
            scopes += ((match['pair'], ('@record', 'Name', 'PosNet', 'NegNet')),)
        if any(left.get(path) != right.get(path)
               for owner, fields in scopes for path in (owner+'/'+field for field in fields)):
            continue
        for field in ('X', 'Y', 'Width'):
            path = point+'/'+field
            a, b = (facts.get(path) for facts in (left, right))
            if a == b or path in verified_geometry:
                continue
            inherited_width = ('number', 'shared length', -1)
            if field == 'Width' and (a, b) in ((inherited_width, None), (None, inherited_width)):
                continue
            if (scale is None or a is None or b is None or not a[:2] == b[:2] == ('number', 'shared length')
                    or field == 'Width' and (a[2] <= 0 or b[2] <= 0)):
                break
            value = scale.from_shared(a[2])
            if scale.to_shared(value) != b[2] or scale.from_shared(b[2]) != value:
                break
        else:
            result.update(paths)
    return result


def pcb_unlinked_net_defaults(left, right):
    """Account for writing the explicit unlinked key on the same board net."""
    rules = {}
    for path, fact in right.items():
        if fact != ('integer', '', -1) or not path.endswith('/HiddenId') or path in left:
            continue
        owner = path.removesuffix('/HiddenId')
        if re.fullmatch(_PCB_NET_PATH, owner) and all(left.get(owner+'/'+field) == right.get(owner+'/'+field)
                                                      for field in ('@record', 'Name', 'Number')):
            rules[path] = 'pcb-unlinked-net-id-default'
    return rules


def pcb_dip_net_flag_defaults(left, right):
    """Verify disabled flags initialized in an existing net's fixed DIP record."""
    rules = {}
    for path, fact in right.items():
        if not path.startswith('/Board[1]/Nets[1]/') or fact != _PCB_DISABLED or path in left:
            continue
        owner, field = path.rsplit('/', 1)
        if field not in _PCB_NET_OMITTABLE_FLAGS or not re.fullmatch(_PCB_NET_PATH, owner):
            continue
        if all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in _PCB_NET_IDENTITY):
            rules[path] = 'pcb-dip-disabled-net-flags'
    return rules


def pcb_positional_net_rule_grid(after, left, right, destination, load_asc):
    """Verify exact grid projection of the retained net's derived routing values."""
    candidates = {}
    for path in left.keys() & right.keys():
        if not path.startswith('/Board[1]/Nets[1]/') or left[path] == right[path]:
            continue
        match = _PCB_NET_RULE_COPY.fullmatch(path)
        if match is None or not _positive_length_change(left[path], right[path]):
            continue
        old, new = left[path][2], right[path][2]
        owner = match['owner']
        if (old <= _BINARY_COORDINATE_LIMIT and new == _wire_grid(old)
                and all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in _PCB_NET_IDENTITY)):
            candidates[path] = owner, match['field']
    if not candidates or not hasattr(after, 'select'):
        return {}
    if destination == 'asc':
        nets = after.select('/Board/Nets/Net')
        wire = load_asc().select('/Board/Nets/Net')
        if len(nets) != len(wire):
            return {}
        saved = {}
        for net, raw in zip(nets, wire, strict=True):
            if (raw.values == (net['Name'],) and raw.scalar('Number') == net.ordinal
                    and raw.scalar('NetClass') == net.get('NetClass', -1)):
                saved[net.path] = raw
        candidates = {path: slot for path, slot in candidates.items() if slot[0] in saved
                      and (node := _asc_scalar(saved[slot[0]], slot[1])) is not None
                      and node.arguments[0].kind == 'number' and not node.arguments[0].unit
                      and float(node.values[0]) == right[path][2]}
    return dict.fromkeys(candidates, 'pcb-positional-net-rule-grid')


def omitted_net_ids(left, right, notice_owners, family, destination):
    """Account for the announced loss of a persistent key on the same net."""
    rule = NET_ID_OMISSION_NOTICES.get((family, destination))
    rules = {}
    for owner in notice_owners.get(rule, ()):
        path = owner+'/HiddenId'
        original = left.get(path)
        if original is None or original[:2] != ('integer', ''):
            continue
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in ('@record', 'Name', 'Number')):
            continue
        if family == 'schematic':
            match = _SCHEMATIC_NET_PATH.fullmatch(owner)
            if not match or right.get(path) != ('integer', '', int(match[1])-1):
                continue
        elif not re.fullmatch(_PCB_NET_PATH, owner) or path in right or original[2] == -1:
            continue
        rules[path] = rule
    return rules


def pcb_active_route_projection(left, right, owners, source, destination):
    """Account for selection fields that the PCB XML writer leaves out."""
    filling_defaults = source == 'dipxml' and destination == 'dip'
    if filling_defaults:
        left, right = right, left
    elif destination != 'dipxml':
        return {}
    rules = {}
    for path in left.keys() - right.keys():
        if not path.endswith(('/ActiveLine', '/ActivePoint')) or not (row := _PCB_ACTIVE_ROUTE.fullmatch(path)):
            continue
        net = row['net']
        if any(left.get(net+'/'+name) != right.get(net+'/'+name) for name in ('@record', 'Name', 'Enabled')):
            continue
        value = left[path]
        if value == _PCB_UNASSIGNED:
            rules[path] = 'pcb-xml-inactive-route-default'
        elif not filling_defaults and value[:2] == ('integer', '') and net in owners:
            rules[path] = ACTIVE_ROUTE_SELECTION
    return rules


def pcb_asc_reference_empty_placed_suppliers(before, after, left, right, input_delta):
    """Verify an inserted empty ASC supplier block on the same placement."""
    suffix = '/Suppliers[1]/'
    marker = suffix+'@record'
    candidates = {owner: {} for path in left
                  if path.endswith(marker) and path not in right
                  and re.fullmatch(_PCB_PLACED_PATH, owner := path.removesuffix(marker))}
    if not candidates:
        return {}, {}
    defaults = dict.fromkeys(PCB_ASC_CACHE_SUPPLIER_FIELDS, _EMPTY_TEXT)
    defaults.update({'@record': ('record', '', 'Suppliers'), 'MainSupplier': _PCB_DISABLED})
    for path, fact in left.items():
        owner, sep, field = path.partition(suffix)
        if sep and owner in candidates:
            candidates[owner][field] = fact
    blocked = {owner for facts in (right, *input_delta) for path in facts
               if suffix in path and (owner := path.partition(suffix)[0]) in candidates}
    old, new = ({row.path: row for row in tree.select('/Board/Components/Component')} for tree in (before, after))
    modeled, serialized = {}, {}
    rule = 'pcb-asc-reference-empty-placed-suppliers'
    for owner in candidates.keys() - blocked:
        first, last = old.get(owner), new.get(owner)
        if (candidates[owner] != defaults or first is None or last is None
                or len(first.values) != 2 or first.values != last.values
                or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Name', 'RefDes'))):
            continue
        earlier_number, saved_number = (_asc_scalar(row, 'Number') for row in (first, last))
        if (earlier_number is None or saved_number is None
                or type(earlier_number.values[0]) is not int or earlier_number.values != saved_number.values):
            continue
        supplier = pcb_asc_empty_placed_supplier(first)
        if supplier is None or last.children('Suppliers'):
            continue
        modeled.update(dict.fromkeys((owner+suffix+key for key in defaults), rule))
        removed = {}
        for node in supplier.walk(include_self=True):
            removed[node.path] = removed[node.path+'/@content'] = rule
            for index in range(len(node.arguments)):
                removed[node.path+f'/@{index}'] = rule
        if _order_with_insertions(last, first, removed):
            removed[first.path+'/@content'] = rule
        serialized.update(removed)
    return modeled, serialized


def pcb_asc_placement_angle_precision(before, after, left, right, input_delta):
    """Verify the two emitted angles against the original placed orientation."""
    candidates = [(path, match['owner']) for path in left.keys() & right.keys()
                  if (match := _PCB_ASC_PLACEMENT_ANGLE_PATH.fullmatch(path)) is not None]
    if not candidates:
        return {}, {}
    modeled, serialized = {}, {}
    source, output = input_delta
    radians = ('number', 'radians')
    old, new = ({row.path: row for row in tree.select('/Board/Components/Component')} for tree in (before, after))
    identity = ('@record', 'RefDes', 'HiddenId', 'BottomSide', 'Flipped', 'HorizontalFlip', 'Pattern[1]/Name')
    step = Fraction(1, 1000)
    for path, owner in candidates:
        canonical, saved = left[path], right[path]
        original = source.get(path, None if path in output else saved)
        if (canonical == saved or original is None or canonical[:2] != radians or saved[:2] != radians
                or original[:2] != radians or abs(original[2]) > _BINARY_COORDINATE_LIMIT
                or saved[2] != _wire_grid(original[2])
                or not _pcb_owner_unchanged(left, right, input_delta, owner, identity)):
            continue
        first, last = old.get(owner), new.get(owner)
        if (first is None or last is None or len(first.values) != 2 or first.values != last.values
                or any(first.scalar(name) != last.scalar(name) for name in ('Number', 'Pattern', 'Type'))):
            continue
        a, b = (_asc_scalar(row, 'Angle') for row in (first, last))
        if (a is None or b is None or a.path != b.path
                or any(node.arguments[0].kind != 'number' or node.arguments[0].unit for node in (a, b))
                or not _number_equals(a.values[0], canonical[2]) or not _number_equals(b.values[0], saved[2])):
            continue
        printed = Fraction(a.values[0])
        if (printed/step).denominator == 1 and 2*abs(printed - Fraction(str(original[2]))) <= step:
            modeled[path] = serialized[b.path+'/@0'] = _PCB_ASC_PLACEMENT_ANGLE_PRECISION
    return modeled, serialized


def _pcb_asc_fill_members(before, after, owner):
    for section, fields in _PCB_ASC_FILL_LINES:
        pairs = _pcb_asc_paired_rows(before.child(section), after.child(section), 'pt')
        for index, (old, new) in enumerate(pairs, 1):
            yield f'{owner}/{section}[1]/Line[{index}]', old, new, fields
    polygons = _pcb_asc_paired_rows(before.child('Polygons'), after.child('Polygons'), 'Poly')
    for index, (old, new) in enumerate(polygons, 1):
        yield f'{owner}/Polygons[1]/Poly[{index}]', old, new, ()


def _pcb_asc_fill_rows(before, after, owner):
    for path, old, new, fields in _pcb_asc_fill_members(before, after, owner):
        if fields:
            yield path, old, new, fields, 1
        else:
            for index, (first, second) in enumerate(_pcb_asc_paired_rows(old, new, 'pt'), 1):
                yield f'{path}/Points[1]/pt[{index}]', first, second, ('X', 'Y'), 0


def _pcb_asc_outline_rows(before, after, owner):
    points = _pcb_asc_paired_rows(before.child('Points'), after.child('Points'), 'pt')
    for index, (old, new) in enumerate(points, 1):
        yield f'{owner}/Points[1]/pt[{index}]', old, new, ('X', 'Y'), 0


def pcb_asc_fill_precision(before, after, left, right, input_delta):
    """Verify three-place display of poured geometry against the retained input."""
    length = ('number', 'shared length')
    if not any(path.startswith(_PCB_COPPER_POURS) and fact[:2] == length for path, fact in left.items()):
        return {}, {}

    modeled, serialized = {}, {}
    for pour, first, last in _pcb_asc_pour_pairs(before, after, left, right, input_delta):
        rows = chain(_pcb_asc_fill_rows(first, last, pour+'/Fill[1]'), _pcb_asc_outline_rows(first, last, pour))
        for owner, a, b, names, labels in rows:
            if any(row.children() or len(row.arguments) != len(names)+labels for row in (a, b)):
                continue
            rule = _PCB_ASC_FILL_PRECISION if owner.startswith(pour+'/Fill[1]/') else _PCB_ASC_POUR_OUTLINE_PRECISION
            for column, name in enumerate(names):
                path = owner+'/'+name
                if _pcb_asc_printed_length(path, a.arguments[column], b.arguments[column], left, right,
                                           input_delta, positive=name == 'Width'):
                    modeled[path] = rule
                    if a.path == b.path:
                        serialized[b.path+f'/@{column}'] = rule
    return modeled, serialized


def _pcb_xml_outline_fields(before, after, owner, units, places, left, right, input_delta, *, board_outline=False):
    tables = [record.children('Points') for record in (before, after)]
    if any(len(rows) != 1 or rows[0].arguments for rows in tables):
        return None
    old, new = (rows[0].children() for rows in tables)
    if len(old) != len(new):
        return None
    source, output = input_delta
    length = ('number', 'shared length')
    scale = Fraction(str(SHARED_PER_UNIT[units.units]))
    step = Fraction(1, 10**places)
    rule = _PCB_XML_BOARD_OUTLINE_PRECISION if board_outline else _PCB_XML_POUR_OUTLINE_PRECISION
    modeled, serialized = {}, {}
    for index, (first, last) in enumerate(zip(old, new, strict=True), 1):
        if any(row.kind != 'Point' or row.arguments for row in (first, last)):
            return None
        point = f'{owner}/Points[1]/pt[{index}]'
        if board_outline:
            if (_xml_contents(first, omit=('X', 'Y')) != _xml_contents(last, omit=('X', 'Y'))
                    or not _pcb_owner_unchanged(left, right, input_delta, point, ('@record', 'Arc'))):
                return None
        elif any(len(row.children()) != 2 for row in (first, last)):
            return None
        for field, sign in (('X', 1), ('Y', -1)):
            a, b = (_xml_attribute(row, field) for row in (first, last))
            if a is None or b is None or any(n.arguments[0].kind != 'number' or n.arguments[0].unit for n in (a, b)):
                return None
            printed, retained = a.values[0], b.values[0]
            path = point+'/'+field
            expected = (*length, units.to_shared(sign*float(printed)))
            saved = (*length, units.to_shared(sign*float(retained)))
            authored = source.get(path, None if path in output else saved)
            if (authored is None or authored[:2] != length or left.get(path, expected) != expected
                    or right.get(path, saved) != saved or units.from_shared(sign*authored[2]) != float(retained)):
                return None
            if printed == retained:
                continue
            if board_outline:
                if not _xml_measured_rounding(a, b, places, include_zero=True):
                    return None
            else:
                number = Fraction(printed)
                exact = sign*Fraction(str(authored[2])) / scale
                if ((number/step).denominator != 1 or 2*abs(number-exact) > step
                        or units.from_shared(sign*saved[2]) != float(retained)):
                    return None
            serialized[b.path+'/@0'] = rule
            if path in left and path in right:
                modeled[path] = rule
    return modeled, serialized


def pcb_xml_pour_outline_precision(before, after, left, right, input_delta):
    """Verify the complete ordered, independently saved pour boundary."""
    roots = tuple(tree.one('/Source') for tree in (before, after))
    declared, written = (tuple(_xml_key(root, key) for key in ('Version', 'Units')) for root in roots)
    profile, unit = declared
    places = _PCB_XML_OUTLINE_PLACES.get(profile, {}).get(unit)
    if declared != written or places is None:
        return {}, {}
    scope = '/Source/Board/CopperPours/CopperPour'
    old, new = (tree.select(scope) for tree in (before, after))
    if len(old) != len(new):
        return {}, {}
    units = LengthUnits(unit)
    modeled, serialized = {}, {}
    for index, (first, last) in enumerate(zip(old, new, strict=True), 1):
        if (not _same_xml_id(first, last) or _xml_key(first, 'Lay') != _xml_key(last, 'Lay')
                or first.scalar('NetId', -1) != last.scalar('NetId', -1)):
            continue
        owner = f'{_PCB_COPPER_POURS}CopperPour[{index}]'
        if not _pcb_owner_unchanged(left, right, input_delta, owner, _PCB_POUR_IDENTITY):
            continue
        evidence = _pcb_xml_outline_fields(first, last, owner, units, places, left, right, input_delta)
        if evidence is not None:
            point_model, point_text = evidence
            modeled.update(point_model)
            serialized.update(point_text)
    return modeled, serialized


def pcb_xml_board_outline_precision(before, after, left, right, input_delta):
    profile, unit = _same_pcb_xml_placement_units(before, after)
    places = _PCB_XML_OUTLINE_PLACES.get('4.3.0.5', {}).get(unit)
    if profile != '4.3.0.5' or places is None:
        return {}, {}
    old, new = (tree.select('/Source/Board/BoardOutline') for tree in (before, after))
    if len(old) != 1 or len(new) != 1:
        return {}, {}
    evidence = _pcb_xml_outline_fields(old[0], new[0], _PCB_BOARD, LengthUnits(unit), places, left, right, input_delta,
                                       board_outline=True)
    return evidence if evidence is not None else ({}, {})


def pcb_xml_pour_outline_units(after, left, right):
    """Verify fixed display-unit projections of a retained boundary."""
    if not hasattr(after, 'root') or (unit := after.root.get('Units')) is None:
        return {}
    units = LengthUnits(unit)
    length = ('number', 'shared length')
    verified = defaultdict(list)
    changed = set()
    for path in left.keys() | right.keys():
        if not path.startswith(_PCB_COPPER_POURS):
            continue
        a, b = left.get(path), right.get(path)
        if a == b or (match := _PCB_POUR_FIELD.fullmatch(path)) is None:
            continue
        owner, field = match['pour'], match['field']
        if field not in _PCB_POUR_IDENTITY and not field.startswith('Points[1]/'):
            continue
        if (a is None or b is None or a[:2] != length or b[:2] != length
                or not _PCB_POUR_POINT.fullmatch(field)):
            changed.add(owner)
            continue
        display = units.from_shared(a[2])
        if units.to_shared(display) != b[2] or units.from_shared(b[2]) != display:
            changed.add(owner)
        else:
            verified[owner].append(path)
    return {path: _PCB_XML_POUR_OUTLINE_UNITS for owner, paths in verified.items() if owner not in changed for path in paths}


def pcb_xml_omitted_calculated_fill(left, right, owners, accepted):
    """Account for a reported whole fill omission on a retained pour."""
    fills = {}
    for path in owners:
        match = _PCB_POUR_FIELD.fullmatch(path)
        if match and match['field'] == 'Fill[1]':
            fills[match['pour']] = []
    blocked = set()
    if not fills:
        return {}
    for path in left.keys() | right.keys():
        if not path.startswith(_PCB_COPPER_POURS) or left.get(path) == right.get(path):
            continue
        match = _PCB_POUR_FIELD.fullmatch(path)
        if not match or match['pour'] not in fills:
            continue
        owner, field = match['pour'], match['field']
        if field in _PCB_POUR_IDENTITY or (field.startswith('Points[1]/')
                                           and accepted.get(path) != _PCB_XML_POUR_OUTLINE_UNITS):
            blocked.add(owner)
        elif field.startswith('Fill[1]/'):
            if path in right:
                blocked.add(owner)
            else:
                fills[owner].append(path)
    record = ('record', '', 'PcbPourFill')
    return {path: PCB_XML_FILL_RECALCULATION for owner, paths in fills.items()
            if owner not in blocked and left.get(owner+'/Fill[1]/@record') == record
            and owner+'/Fill[1]/@record' not in right
            for path in paths}


def pcb_dip_unavailable_fill(before, left, right, owners):
    """Verify an unfilled export without clearing an available fill."""
    if not hasattr(before, 'select'):
        return {}
    eligible = {owner: {} for owner in owners if _PCB_POUR_FIELD.fullmatch(owner+'/Poured')
                and left.get(owner+'/Poured') == ('boolean', '', True) and right.get(owner+'/Poured') == _PCB_DISABLED
                and not before.select(owner+'/Fill')}
    blocked = set()
    if not eligible:
        return {}
    coordinates = defaultdict(list)
    length = ('number', 'shared length')
    for path in left.keys() | right.keys():
        if not path.startswith(_PCB_COPPER_POURS) or left.get(path) == right.get(path):
            continue
        match = _PCB_POUR_FIELD.fullmatch(path)
        if not match or match['pour'] not in eligible:
            continue
        owner, field = match['pour'], match['field']
        if field.startswith('Fill[1]/'):
            eligible[owner][field] = right.get(path)
        elif field.startswith('Points[1]/'):
            a, b = left.get(path), right.get(path)
            if (_PCB_POUR_POINT.fullmatch(field) and a is not None and b is not None and a[:2] == b[:2] == length
                    and abs(a[2]) <= _BINARY_COORDINATE_LIMIT and b[2] == _wire_grid(a[2])):
                coordinates[owner].append(path)
            else:
                blocked.add(owner)
        elif field != 'Poured' and field in _PCB_POUR_IDENTITY:
            blocked.add(owner)
    empty = {field+'/@record': ('record', '', kind) for field, kind in (
        ('Fill[1]', 'PcbPourFill'), ('Fill[1]/Lines[1]', 'PcbFillLines'),
        ('Fill[1]/Polygons[1]', 'PcbFillPolygons'), ('Fill[1]/SpokeLine[1]', 'PcbSpokeLines'),
    )}
    rules = {}
    for owner, fields in eligible.items():
        if owner not in blocked and (fields == empty or not fields):
            rules[owner+'/Poured'] = PCB_DIP_FILL_UNAVAILABLE
            rules.update((owner+'/'+field, PCB_DIP_FILL_UNAVAILABLE) for field in fields)
            rules.update((path, 'pcb-dip-unavailable-fill-boundary-grid') for path in coordinates[owner])
    return rules


def _pcb_asc_phase_pair_slots(first, last, unpaired):
    a, b = ((row.values[15], row.values[18]) for row in (first, last))
    return (a == b or a[0] == b[0] == -1 and {a[1], b[1]} == {-1, 0}
            or unpaired and _pcb_unused_pair_index_change(a, b))


def pcb_asc_trace_precision(before, after, left, right, input_delta, *, legacy_tuning=False):
    """Verify position, width and legacy tuning prints on matched route points."""
    nets = _PCB_BOARD+'/Nets[1]/'
    if not any(path.startswith(nets) and '/Traces[1]/' in path for path in left):
        return {}, {}

    phase_traces = {path.rpartition('/Points[1]/')[0] for path in left.keys() & right.keys()
                    if path.startswith(nets) and path.endswith(('/PhaseFwd', '/PhaseBack'))} if legacy_tuning else set()
    unused_endpoints = pcb_asc_pad_endpoint_slots(before, after) if phase_traces else {}
    unpaired_nets = ({net.path for _, net in _matching_unpaired_pcb_nets(before, after, asc=True)}
                     if phase_traces else set())
    lengths = ((0, 'X'), (1, 'Y'), (4, 'Width'))
    modeled, serialized = {}, {}
    for net_index, first, last in _pcb_asc_net_pairs(before, after):
        net = f'{nets}Net[{net_index}]'
        if not _pcb_owner_unchanged(left, right, input_delta, net, ('@record', 'Name', 'Number')):
            continue
        traces = _pcb_asc_paired_rows(first.child('Lines'), last.child('Lines'), 'Line')
        for trace_index, (a, b) in enumerate(traces, 1):
            if any(a.scalar(name) != b.scalar(name) for name in ('OldNumber', 'ConnectMode1', 'ConnectMode2')):
                continue
            trace = f'{net}/Traces[1]/Trace[{trace_index}]'
            if not _pcb_owner_unchanged(left, right, input_delta, trace, ('@record', 'Target1', 'Target2', 'Group')):
                continue
            phase = trace in phase_traces and _pcb_asc_same_trace_owner(a, b, unused_endpoints)
            points = _pcb_asc_paired_rows(a.child('Points'), b.child('Points'), 'pt')
            for point_index, (earlier, later) in enumerate(points, 1):
                point_path = later.path
                if earlier.path != point_path or any(row.children() or len(row.arguments) != 22 for row in (earlier, later)):
                    continue
                point = f'{trace}/Points[1]/Point[{point_index}]'
                if not _pcb_owner_unchanged(left, right, input_delta, point, ('@record', 'Layer', 'Via', 'Arc', 'Jumper')):
                    continue
                old_args, new_args = earlier.arguments, later.arguments
                for column, field in lengths:
                    path = point+'/'+field
                    if _pcb_asc_printed_length(path, old_args[column], new_args[column], left, right,
                                               input_delta, positive=field == 'Width'):
                        modeled[path] = _PCB_ASC_TRACE_PRECISION
                        serialized[point_path+f'/@{column}'] = _PCB_ASC_TRACE_PRECISION
                if not legacy_tuning or (not phase and old_args[21].value == new_args[21].value):
                    continue
                if (not _pcb_owner_unchanged(left, right, input_delta, point, ('Meander', 'PairTarget', 'PairNecked'))
                        or any(earlier.values[i] != later.values[i] for i in (2, 7, 9, 10, 20))
                        or any(earlier.values[i] != later.values[i] and point_path+f'/@{i}' not in serialized
                               for i, _ in lengths)):
                    continue
                if (old_args[21].value != new_args[21].value
                        and _pcb_asc_printed_angle(point+'/MeanderAngle', old_args[21], new_args[21],
                                                  left, right, input_delta)):
                    modeled[point+'/MeanderAngle'] = _PCB_ASC_TRACE_PRECISION
                    serialized[point_path+'/@21'] = _PCB_ASC_TRACE_PRECISION
                if (not phase or old_args[16:18] == new_args[16:18] or earlier.values[19] != later.values[19]
                        or not _pcb_asc_phase_pair_slots(earlier, later, last.path in unpaired_nets)
                        or any(point_path+f'/@{column}' not in serialized
                               and (earlier.values[column] != later.values[column]
                                    or not _pcb_owner_unchanged(left, right, input_delta, point, (field,)))
                               for column, field in (*lengths, (21, 'MeanderAngle')))):
                    continue
                for column, field in ((16, 'PhaseFwd'), (17, 'PhaseBack')):
                    path = point+'/'+field
                    if _pcb_asc_printed_length(path, old_args[column], new_args[column], left, right, input_delta):
                        modeled[path] = _PCB_ASC_PHASE_PRECISION
                        serialized[point_path+f'/@{column}'] = _PCB_ASC_PHASE_PRECISION
    return modeled, serialized


def _pcb_changed_teardrop_targets(before, after):
    changed = set()
    for path in before.keys() | after.keys():
        if '/ConnectedTeardrops[1]/' in path and path.endswith('/Teardrop'):
            old, new = before.get(path), after.get(path)
            if old != new:
                changed.update(fact[2] for fact in (old, new) if fact is not None and fact[0] == 'reference')
    return changed


def _pcb_asc_teardrop_rows(first, last, owner):
    rows = []
    for name in ('DrawX', 'DrawY'):
        old, new = (_asc_scalar(shape, name) for shape in (first, last))
        if old is not None and new is not None:
            rows.append((owner, old, new, (name,)))
        elif first.child(name) is not None or last.child(name) is not None:
            return ()
    a, b = (shape.child('Points') for shape in (first, last))
    if a is None or b is None:
        return ()
    vertices = tuple(_pcb_asc_paired_rows(a, b, 'Point'))
    if len(vertices) < 3:
        return ()
    for index, (old, new) in enumerate(vertices, 1):
        rows.append((f'{owner}/Points[1]/pt[{index}]', old, new, ('X', 'Y')))
    return rows


def _pcb_asc_teardrop_differences(first, last, owner, left, right, input_delta):
    differences = []
    for path, old, new, names in _pcb_asc_teardrop_rows(first, last, owner):
        if old.path != new.path or any(row.children() or len(row.arguments) != len(names) for row in (old, new)):
            return ()
        for column, (name, a, b) in enumerate(zip(names, old.arguments, new.arguments)):
            field = path+'/'+name
            if _pcb_asc_printed_length(field, a, b, left, right, input_delta):
                differences.append((field, new.path+f'/@{column}'))
            elif ((a.kind, a.unit, a.value) != (b.kind, b.unit, b.value)
                  or not _pcb_owner_unchanged(left, right, input_delta, path, (name,))):
                return ()
    return differences


def pcb_asc_teardrop_precision(before, after, left, right, input_delta):
    """Verify the display precision of a retained polygon and its drawing anchor."""
    nets = _PCB_BOARD+'/Nets[1]/'
    if not any(path.startswith(nets) and '/Teardrops[1]/' in path for path in left):
        return {}, {}
    changed_targets = (_pcb_changed_teardrop_targets(left, right)
                       | _pcb_changed_teardrop_targets(*input_delta))
    modeled, serialized = {}, {}
    for net_index, first, last in _pcb_asc_net_pairs(before, after):
        net = f'{nets}Net[{net_index}]'
        if not _pcb_owner_unchanged(left, right, input_delta, net, ('@record', 'Name', 'Number')):
            continue
        polygons = _pcb_asc_paired_rows(first.child('Teardrops'), last.child('Teardrops'), 'Teardrop')
        for index, (a, b) in enumerate(polygons, 1):
            owner = f'{net}/Teardrops[1]/Teardrop[{index}]'
            if (owner in changed_targets or a.scalar('Layer') != b.scalar('Layer')
                    or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Layer'))):
                continue
            for path, raw in _pcb_asc_teardrop_differences(a, b, owner, left, right, input_delta):
                modeled[path] = serialized[raw] = _PCB_ASC_TEARDROP_PRECISION
    return modeled, serialized


def _pcb_asc_region_members(first, last, fill, left, right):
    """Pair saved region selectors to the canonical references and their numbers."""
    table = fill+'/Regions[1]'
    groups = {table+'/@record': ('record', '', 'PcbPourRegions')}
    modeled, serialized = set(), set()
    for path, old, new, fields in _pcb_asc_fill_members(first, last, fill):
        column = len(fields)
        if any(len(row.arguments) != column+1 or row.arguments[column].kind != 'number'
               or row.arguments[column].unit for row in (old, new)):
            return set(), set()
        label, unassigned = (row.values[column] for row in (old, new))
        if unassigned != -1 or label < -1 or label != int(label):
            return set(), set()
        if label == -1:
            continue
        selector, number = path+'/Region', path+'/RegionId'
        target = left.get(selector)
        if (target is None or target[:2] != ('reference', '') or not target[2].startswith(table+'/Region[')
                or right.get(selector) != _NO_REFERENCE or left.get(number) != ('integer', '', label)
                or right.get(number) != ('integer', '', -1) or old.path != new.path):
            return set(), set()
        groups[target[2]+'/@record'] = ('record', '', 'PcbPourRegion')
        groups[target[2]+'/Number'] = ('integer', '', label)
        modeled.update((selector, number))
        serialized.add(new.path+f'/@{column}')
    if not modeled or any(left.get(path) != fact or path in right for path, fact in groups.items()):
        return set(), set()
    return modeled | groups.keys(), serialized


def pcb_asc_legacy_pour_regions(before, after, left, right, input_delta, model_rules):
    """Account for canonical grouping of the same fill from an unclassified legacy DIP."""
    if not any(path.startswith(_PCB_COPPER_POURS) and path.endswith('/Regions[1]/@record') for path in left):
        return {}, {}

    def pour_body_changes(old, new):
        by_pour = defaultdict(set)
        for path in old.keys() | new.keys():
            if not path.startswith(_PCB_COPPER_POURS) or old.get(path) == new.get(path):
                continue
            pour, _, member = path[len(_PCB_COPPER_POURS):].partition(']/')
            if member.startswith(('Points[1]/', 'Fill[1]/')):
                by_pour[_PCB_COPPER_POURS+pour+']'].add(path)
        return by_pour

    source_changes = pour_body_changes(*input_delta)
    reference_changes = pour_body_changes(left, right)
    modeled, serialized = {}, {}
    for pour, first, last in _pcb_asc_pour_pairs(before, after, left, right, input_delta):
        a, b = (_asc_scalar(row, 'Regions_Counted') for row in (first, last))
        if (a is None or b is None or a.values != ('Y',) or b.values != ('N',) or a.path != b.path
                or source_changes.get(pour)):
            continue
        members, labels = _pcb_asc_region_members(first, last, pour+'/Fill[1]', left, right)
        if not members or any(path not in members and model_rules.get(path) not in
                              (_PCB_ASC_FILL_PRECISION, _PCB_ASC_POUR_OUTLINE_PRECISION)
                              for path in reference_changes[pour]):
            continue
        modeled.update(dict.fromkeys(members, _PCB_ASC_LEGACY_REGIONS))
        serialized.update(dict.fromkeys(labels | {b.path+'/@0'}, _PCB_ASC_LEGACY_REGIONS))
    return modeled, serialized


def _signed_drc_clearance_change(path, a, b, left, right):
    length = ('number', 'shared length')
    if (a is None or b is None or a[:2] != length or b[:2] != length
            or a[2] >= 0 or b[2] >= 0 or -1 in (a[2], b[2])):
        return False
    match = _PCB_DRC_CLEARANCE.fullmatch(path)
    if match is None or match['field'] not in _PCB_ASC_CLEARANCE_CELLS:
        return False
    profile = match['profile']
    layer = f"{profile}/LayClearances[1]/LayClearance[{match['row']}]"
    identity = (f'{profile}/@record', f'{profile}/Name', f'{profile}/AllLayers', f'{profile}/CheckClearance',
                f'{layer}/@record', f'{layer}/Layer', f'{layer}/ClearanceDetails[1]/@record')
    return all(left.get(field) == right.get(field) for field in identity)


def pcb_binary_projections(before, after, left, right, owners, version):
    rules = pcb_binary_defaults(before, after, left, right, owners) if owners else {}
    if owners and (classes := owners.get(PCB_DIP_INHERITED_CLASS_RULES)):
        rules.update(pcb_inherited_class_layer_rules(before, after, left, right, classes))
    if version >= 53 and _PCB_PROJECT_DIR not in left and right.get(_PCB_PROJECT_DIR) == _EMPTY_TEXT:
        rules[_PCB_PROJECT_DIR] = _PCB_EMPTY_PROJECT_DIR
    if version >= 46:
        rules.update(pcb_inherited_placement_clearance(left, right))
    candidates = []
    blocked = set()
    for path in left.keys() | right.keys():
        a, b = left.get(path), right.get(path)
        if a == b:
            continue
        if a is None or b is None:
            owner, _, name = path.rpartition('/')
            if (default := _PCB_DIP_FIELD_DEFAULTS.get(name)) is not None:
                since, value, rule, scope = default
                expected = (None, value) if version >= since else (value, None)
                identity = owner+'/@record'
                if (a, b) == expected and scope.fullmatch(owner) and left.get(identity) == right.get(identity):
                    rules[path] = rule
        if (stack := _PCB_STACK_ROW.match(path)) is not None:
            member = path[stack.end():]
            material, _, name = member.rpartition('/')
            unit = _PCB_STACK_UNITS.get(name) if material == '/Material[1]' else None
            owner, rule = stack[0], _PCB_STACK_GRID
            if unit is None:
                blocked.add(owner)
        elif (drawing := _PCB_CACHED_DRAWING.match(path)) is not None:
            member = path[drawing.end():]
            unit = 'shared length' if _DRAWING_POINT.fullmatch(member) else None
            owner, rule = drawing[0], _PCB_CACHED_POINT_GRID
            if (member in ('/@record', '/Enabled', '/Type', '/Layer', '/Group', '/Pad')
                    or (member.startswith('/Points_New[') and (a is None or b is None))):
                blocked.add(owner)
        elif _PCB_RULE_LENGTH.fullmatch(path):
            if ((_positive_length_change(a, b) or _signed_drc_clearance_change(path, a, b, left, right))
                    and abs(a[2]) <= _BINARY_COORDINATE_LIMIT
                    and b[2] == _wire_grid(a[2])):
                rules[path] = _PCB_RULE_GRID
            continue
        else:
            continue
        if (unit is not None and a is not None and b is not None and a[:2] == b[:2] == ('number', unit)
                and abs(a[2]) <= _BINARY_COORDINATE_LIMIT and b[2] == _wire_grid(a[2])):
            candidates.append((owner, path, rule))
    rules.update((path, rule) for owner, path, rule in candidates if owner not in blocked)
    rules.update(pcb_pad_angle_grid(left, right))
    rules.update(pcb_placement_angle_grid(left, right, binary=True))
    rules.update(pcb_binary_empty_tables(left, right, version))
    return rules


def pcb_inherited_class_layer_rules(before, after, left, right, owners):
    """Verify required DIP rows that encode only inherited class settings."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    suffix = '/LayProperties[1]/'
    added = defaultdict(dict)
    for path, fact in right.items():
        owner, separator, field = path.partition(suffix)
        if separator and owner in owners:
            added[owner][field] = fact

    unit = 'shared length'
    inherited = ('number', unit, -1.)
    values = dict.fromkeys(('Width', 'MinWidth', 'MaxWidth', 'Clearance', 'DifClearance',
                            'Neck_Width', 'Neck_DifClearance', 'Neck_MaxLength'), inherited)
    values['@record'] = ('record', '', 'PcbClassLayerProperty')
    values['ClearanceDetails[1]/@record'] = ('record', '', 'PcbClassClearanceDetails')
    values.update(dict.fromkeys((f'ClearanceDetails[1]/{field}' for field in _PCB_CLASS_CLEARANCES), inherited))
    board = after.one('/Board')
    layers = board.select('Layers/Layer')
    rules = {}
    for owner, facts in added.items():
        if re.fullmatch(_PCB_NET_CLASS, owner) is None:
            continue
        old, saved = before.select(owner), after.select(owner)
        if len(old) != 1 or len(saved) != 1 or old[0].select('LayProperties/LayProperty'):
            continue
        if (old[0]['Name'] != saved[0]['Name']
                or any(old[0].get(field, 0) != saved[0].get(field, 0) for field in ('HiddenID', 'Type'))):
            continue
        uniform = saved[0].get('AllLayers', False)
        if uniform != old[0].get('AllLayers', False):
            continue
        expected = {} if old[0].select('LayProperties') else {'@record': ('record', '', 'PcbClassLayerProperties')}
        for index, layer in enumerate((None,) if uniform else layers, 1):
            row = f'LayProperty[{index}]/'
            expected.update((row+field, fact) for field, fact in values.items())
            expected[row+'Lay'] = ('integer', '', -1 if layer is None else index - 1)
            expected[row+'LayerName'] = ('text', '', '' if layer is None else layer['Name'])
            expected[row+'Layer'] = ('null', '', None) if layer is None else ('reference', '', layer.path)
        table = owner+suffix
        if facts != expected or any(table+field in left for field in expected):
            continue
        rules.update(dict.fromkeys((table+field for field in expected), PCB_DIP_INHERITED_CLASS_RULES))
        if before.one('/Board').target('DefaultClass') == old[0] and board.target('DefaultClass') == saved[0]:
            for name in ('TraceWidth', 'TraceClearance'):
                path = f'{_PCB_SETTINGS}/Routing[1]/{name}'
                if left.get(path) in (None, ('null', unit, None)) and right.get(path) == inherited:
                    rules[path] = PCB_DIP_INHERITED_CLASS_RULES
    return rules


def _positive_length_change(a, b):
    return (a is not None and b is not None and a != b
            and a[:2] == b[:2] == ('number', 'shared length') and a[2] > 0 and b[2] > 0)


def pcb_xml_length_units(after, left, right):
    """Verify binary floating-point conversions through the saved display unit."""
    if not hasattr(after, 'root'):
        return {}
    candidates = [path for path in left.keys() & right.keys()
                  if _positive_length_change(left[path], right[path])
                  and (_PCB_RULE_LENGTH.fullmatch(path) or _PCB_XML_LENGTH.fullmatch(path)
                       or _PCB_XML_CLASS_CLEARANCE.fullmatch(path))]
    if not candidates:
        return {}
    unit = after.root.get('Units')
    if unit is None:
        return {}
    units = LengthUnits(unit)
    rules = {}
    for path in candidates:
        if cell := _PCB_XML_CLASS_CLEARANCE.fullmatch(path):
            owner = cell['cell']
            identity = [owner+'/'+field for field in ('@record', 'Class1', 'Class2', 'AllLayers')]
            if cell['layer']:
                identity.extend(owner+cell['layer']+'/'+field for field in ('@record', 'Layer'))
            if any(left.get(key) != right.get(key) for key in identity):
                continue
        display = units.from_shared(left[path][2])
        actual = right[path][2]
        if units.to_shared(display) == actual and units.from_shared(actual) == display:
            rules[path] = _PCB_XML_RULE_LENGTH_UNITS
    return rules


def pcb_calculated_placement_extents(before, after, left, right, *, format):
    """Verify dimensions regenerated from the same placed footprint envelope."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    for path in left.keys() & right.keys():
        if not path.endswith(('/Width', '/Height')):
            continue
        match = _PCB_PLACED_EXTENT.fullmatch(path)
        if match and left[path][:2] == right[path][:2] == ('number', 'shared length'):
            candidates[match['owner']][match['axis']] = path
    rules = {}
    for owner, axes in candidates.items():
        a, b = (document.select(owner) for document in (before, after))
        if len(a) != 1 or len(b) != 1:
            continue
        first, saved = a[0], b[0]
        if (first.get('BottomSide', False) != saved.get('BottomSide', False)
                or any(first.get(field) != saved.get(field) for field in ('RefDes', 'UpdateId'))):
            continue
        former, current = (row.one('Pattern') for row in (first, saved))
        if any(former[field] != current[field] for field in ('Name', 'Type')):
            continue
        if format in ('asc', 'dip') and current['Type'] != 15:
            continue
        if format == 'dip':
            old_holes, new_holes = (pattern.select('Holes/Hole') for pattern in (former, current))
            if len(old_holes) != 1 or len(new_holes) != 1:
                continue
            old_hole, new_hole = old_holes[0], new_holes[0]
            if (not old_hole['Enabled'] or former['Width'] != former['Height']
                    or former['Width'] != old_hole['HoleDiam']
                    or any(old_hole[field] != new_hole[field] for field in ('Enabled', 'X', 'Y', 'Diam', 'HoleDiam'))):
                continue
        try:
            old_bounds, new_bounds = (pattern_bounds(pattern) for pattern in (former, current))
        except ValueError:
            continue
        if old_bounds is None or new_bounds is None:
            continue
        for axis, path in axes.items():
            old_extent, new_extent = (getattr(bounds, axis.lower()) for bounds in (old_bounds, new_bounds))
            if (old_extent == new_extent > 0 and former[axis] == left[path][2]
                    and current[axis] == right[path][2] == new_extent):
                rules[path] = (f'pcb-{format}-recalculated-mounting-hole-extent' if format in ('asc', 'dip')
                               else 'pcb-xml-recalculated-placement-extent')
    return rules


def pcb_class_inheritance(left, right, source, destination):
    """An omitted XML clearance and the saved -1 marker both inherit the class value."""
    if destination == 'dipxml':
        inherited, omitted = left, right
    elif source == 'dipxml' and destination in ('asc', 'dip'):
        inherited, omitted = right, left
    else:
        return {}
    tables = defaultdict(dict)
    for path, fact in inherited.items():
        if (match := _PCB_CLASS_DETAILS.fullmatch(path)) is not None:
            tables[match['table']][match['field']] = fact

    rule = _PCB_CLASS_INHERITANCE
    marker = ('number', 'shared length', -1)
    record = ('record', '', 'PcbClassClearanceDetails')
    empty_table = dict.fromkeys(_PCB_CLASS_CLEARANCES, marker) | {'@record': record}
    rules = {}
    for table, facts in tables.items():
        owner = table.removesuffix('/ClearanceDetails[1]')
        net_class = owner.rsplit('/LayProperties[1]/', 1)[0]
        identities = (owner+'/@record', owner+'/Layer', net_class+'/@record', net_class+'/Name', net_class+'/AllLayers')
        if any(left.get(path) != right.get(path) for path in identities):
            continue
        omitted_record = omitted.get(table+'/@record')
        if facts.get('@record') != omitted_record:
            if omitted_record is not None or facts != empty_table:
                continue
            rules[table+'/@record'] = rule
        for field in _PCB_CLASS_CLEARANCES:
            path = table+'/'+field
            if facts.get(field) == marker and path not in omitted:
                rules[path] = rule
    return rules


def pcb_binary_empty_tables(left, right, version):
    """Verify mandatory binary containers without accepting any added entries."""
    suppliers = defaultdict(dict)
    for path in right:
        owner, separator, field = path.partition('/Suppliers[1]/')
        if version >= 51 and separator and _PCB_DIP_SUPPLIER_OWNER.fullmatch(owner):
            suppliers[owner][field] = right[path]

    rules = {}
    cached = dict.fromkeys((*PCB_ASC_CACHE_SUPPLIER_FIELDS, 'SourceLocator'), _EMPTY_TEXT)
    cached['@record'] = ('record', '', 'Suppliers')
    placed = dict(cached)
    placed['Prices[1]/@record'] = ('record', '', 'Prices')
    if version >= 52:
        placed['MainSupplier'] = _PCB_DISABLED
    for owner, fields in suppliers.items():
        table = owner+'/Suppliers[1]/'
        is_cached = _PCB_CACHED_PART.fullmatch(owner) is not None
        expected = cached if is_cached else placed
        if (fields == expected and table+'@record' not in left
                and left.get(owner+'/@record') == right.get(owner+'/@record')):
            rules.update((table+field, _PCB_DIP_EMPTY_SUPPLIERS) for field in fields)

    if version >= 47:
        rules.update(pcb_empty_cached_groups(left, right, 'dip'))
    return rules


def pcb_empty_cached_groups(left, right, destination):
    """Verify empty group tables initialized for existing cached objects."""
    groups = defaultdict(dict)
    for path, fact in right.items():
        if (group := _PCB_CACHE_GROUP.fullmatch(path)) is not None:
            groups[group['owner'], group['table']][group['field']] = fact
    rules = {}
    rule = f'pcb-{destination}-empty-cache-groups'
    for (owner, table), fields in groups.items():
        path = owner+'/'+table+'/@record'
        actual_table = 'Groups[1]' if _PCB_CACHED_PART.fullmatch(owner) else 'Pattern_Groups[1]'
        identity = ('@record', 'Name', 'PartName', 'PartType', 'RefDes', 'Type')
        if (table == actual_table and path not in left
                and all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in identity)
                and fields == {'@record': ('record', '', 'PcbLocalGroups')}):
            rules[path] = rule
    return rules


_PCB_EMPTY_MEMBER_TABLES = {
    'AssemblyExclude[1]': ('PcbAssemblyExclusions', re.compile(_PCB_PLACED_PATH), ('RefDes', 'HiddenId'), 50),
    'Teardrops[1]': ('PcbTeardrops', re.compile(_PCB_NET_PATH), ('Name', 'Number'), 49),
    'ConnectedTeardrops[1]': ('PcbTraceTeardrops', re.compile(_PCB_NET_PATH + r'/Traces\[1\]/Trace\[\d+\]'),
                              ('Target1', 'Target2', 'Group'), 49),
}
_PCB_TEXT_PLACEMENT_OWNER = re.compile(
    rf'(?P<placement>{_PCB_PLACED_PATH})(?:(?P<pattern>/Pattern\[1\])(?:{_PAD_ORDINAL})?)?')
_PCB_EMPTY_PLACEMENT_DIMENSIONS = {'Dimensions[1]': 'PcbPatternDimensions'}
_PCB_EMPTY_PLACEMENT_CONNECTIONS = {
    'IntConRecords[1]': 'PcbInternalConnectionDefinitions',
    'InternalConnections[1]': 'PcbInternalConnectionPolicies',
}
_PCB_XML_EMPTY_PAD_TABLES = {
    'BlindLayer[1]': 'BlindPadLayers', 'HideLayer[1]': 'HiddenPadLayers', 'CustomSpokes[1]': 'PadThermals',
}


def _same_pcb_through_via(before, after, part, pad, left, right):
    if left.get(part+'/Via') != right.get(part+'/Via') or before.one(part).target('Via') is None:
        return False
    for model in (before, after):
        pads = model.select(part+'/Pattern/Pads/Pad')
        if len(pads) != 1 or pads[0].path != pad or pads[0]['EffectiveBlindLayers']:
            return False
    return True


def pcb_placement_defaults(before, after, left, right, destination, version):
    """Verify empty placed tables and documented defaults on the same objects."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    if (destination, version) == ('asc', 53):
        tables = _PCB_EMPTY_PLACEMENT_DIMENSIONS | _PCB_EMPTY_PLACEMENT_CONNECTIONS
        table_rule = 'pcb-asc-empty-placement-table'
    elif destination == 'dip':
        tables = _PCB_EMPTY_PLACEMENT_DIMENSIONS
        if version is not None and version >= 47:
            tables = tables | _PCB_EMPTY_PLACEMENT_CONNECTIONS
        table_rule = 'pcb-dip-empty-placement-dimensions'
    elif destination == 'dipxml':
        tables = _PCB_XML_EMPTY_PAD_TABLES | _PCB_EMPTY_PLACEMENT_DIMENSIONS | _PCB_EMPTY_PLACEMENT_CONNECTIONS
        table_rule = 'pcb-xml-empty-pad-option-table'
    else:
        return {}

    rules, placement_kinds, through_pads = {}, {}, {}
    for path in left.keys() ^ right.keys():
        shield = path.endswith('/ShieldGroup')
        if shield:
            if destination != 'dipxml' or right.get(path) != _PCB_UNASSIGNED:
                continue
            owner, _, name = path.rpartition('/')
        else:
            if not path.endswith('/@record'):
                continue
            table = path.removesuffix('/@record')
            owner, _, name = table.rpartition('/')
            added = path in right
            if destination == 'dipxml':
                # XML omits empty pad options and initializes empty placement tables.
                if added == (name in _PCB_XML_EMPTY_PAD_TABLES):
                    continue
            elif added != (destination == 'dip'):
                continue
            document, present = (after, right) if added else (before, left)
            if name not in tables or present[path] != ('record', '', tables[name]):
                continue
        placement = _PCB_TEXT_PLACEMENT_OWNER.fullmatch(owner)
        if placement is None:
            continue
        if placement['pad'] and not _same_pcb_pad(owner+'/ShieldGroup', left, right):
            continue
        part = placement['placement']
        if part not in placement_kinds:
            identity = ('@record', 'RefDes', 'HiddenId', 'Pattern[1]/Type')
            if destination == 'dip':
                identity += ('Name', 'Pattern[1]/@record', 'Pattern[1]/Name')
            rows = before.select(part+'/Pattern[1]')
            placement_kinds[part] = (rows[0]['Type'] if len(rows) == 1 and
                                     all(left.get(part+'/'+key) == right.get(part+'/'+key) for key in identity)
                                     else None)
        kind = placement_kinds[part]
        if kind is None:
            continue
        if placement['pad'] and kind == 16 and destination == 'dipxml':
            if owner not in through_pads:
                through_pads[owner] = _same_pcb_through_via(before, after, part, owner, left, right)
            if not through_pads[owner]:
                continue
        if shield:
            if not placement['pattern'] or placement['pad']:
                rules[path] = 'pcb-xml-unassigned-placement-shield'
        else:
            if destination in ('asc', 'dip') or (destination == 'dipxml' and added):
                if placement['pad'] or (name == 'Dimensions[1]') != bool(placement['pattern']):
                    continue
                if name != 'Dimensions[1]' and kind not in (15, 16):
                    continue
            elif not placement['pad']:
                continue
            rows = document.select(table)
            if len(rows) == 1 and not rows[0].children():
                if destination == 'dipxml' and added:
                    rules[path] = 'pcb-xml-empty-placement-table'
                elif destination == 'dip' and name in _PCB_EMPTY_PLACEMENT_CONNECTIONS:
                    rules[path] = 'pcb-dip-empty-internal-connection-table'
                else:
                    rules[path] = table_rule
    return rules


def pcb_empty_member_tables(before, after, left, right, destination, version):
    """Verify an empty membership table and the identity of its owner."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    if destination == 'dipxml':
        present, absent, document = left, right, before
    elif (destination == 'asc' and version == 53) or (destination == 'dip' and version is not None):
        present, absent, document = right, left, after
    else:
        return {}

    rules = {}
    for path in present:
        if not path.endswith('/@record') or path in absent:
            continue
        table = path.removesuffix('/@record')
        owner, _, name = table.rpartition('/')
        if name not in _PCB_EMPTY_MEMBER_TABLES:
            continue
        kind, scope, fields, since = _PCB_EMPTY_MEMBER_TABLES[name]
        if (destination == 'dip' and version < since or destination == 'dipxml' and name == 'Teardrops[1]'
                or present[path] != ('record', '', kind) or not scope.fullmatch(owner)):
            continue
        identities = [owner+'/'+field for field in ('@record', *fields)]
        if name == 'ConnectedTeardrops[1]':
            net = owner.split('/Traces[1]/', 1)[0]
            identities.extend(net+'/'+field for field in ('@record', 'Name', 'Number'))
        if any(left.get(field) != right.get(field) for field in identities):
            continue
        rows = document.select(table)
        if len(rows) == 1 and not rows[0].children():
            rules[path] = 'pcb-empty-member-table'
    return rules


def pcb_xml_marking_font_default(left, right, data, version):
    field = _PCB_MARKING_MONO
    omitted = version < 62 and left.get(field) == _PCB_DISABLED and field not in right
    initialized = version >= 62 and field not in left and right.get(field) == _PCB_DISABLED
    if not data or not (omitted or initialized):
        return {}
    try:
        markings = ET.fromstring(data).findall('./Board/Settings/Markings')
    except ET.ParseError:
        return {}
    if len(markings) == 1:
        mono = markings[0].findall('FontMono')
        if omitted and not mono:
            return {field: 'pcb-xml-proportional-marking-font'}
        if (initialized and len(mono) == 1 and mono[0].text == 'N' and not len(mono[0]) and not mono[0].attrib
                and markings[0].findtext('FontVector', 'Y') == 'Y'):
            return {field: 'pcb-xml-vector-marking-monospace-default'}
    return {}


def pcb_assembly_defaults(left, right, source, destination, omissions):
    """Account for independent board flags and absent display settings."""
    if destination == 'dipxml':
        return {path: PCB_XML_ASSEMBLY_DEFAULT_NOTICE for path in _PCB_ASSEMBLY_OBJECTS.intersection(omissions)
                if left.get(path) == _PCB_DISABLED and path not in right}
    if destination != 'dip' or source not in ('asc', 'dipxml'):
        return {}
    defaults = {path: 'pcb-dip-assembly-display-defaults' for path in _PCB_ASSEMBLY_DISPLAY
                if path not in left and right.get(path) == _PCB_DISABLED}
    if source == 'dipxml':
        defaults.update({path: PCB_XML_ASSEMBLY_DEFAULT_NOTICE for path in _PCB_ASSEMBLY_OBJECTS
                         if path not in left and right.get(path) == _PCB_DISABLED})
    return defaults


def pcb_omitted_geometric_line(before, after, left, right, owners, destination):
    """Account for the reported blank without accepting changes to the drawing."""
    rules = {}
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return rules
    for owner in owners:
        types = PCB_GEOMETRIC_DRAWINGS
        if not re.fullmatch(_PCB_BOARD_SHAPE, owner):
            attached = _PCB_XML_ATTACHED_SHAPE.fullmatch(owner) if destination == 'dipxml' else None
            if not attached:
                continue
            container = attached['container']
            identity = (owner+'/@record', owner+'/Group', container+'/Name')
            if attached['symbol']:
                types = _PCB_SYMBOL_GEOMETRIC_DRAWINGS
                identity += (container+'/PartName',)
            else:
                types = _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS
                placed = container.rsplit('/', 1)[0]
                identity += (placed+'/RefDes', placed+'/HiddenId', placed+'/BottomSide')
            if any(left.get(path) != right.get(path) for path in identity):
                continue
        earlier, later = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(later) != 1:
            continue
        shape, saved = earlier[0], later[0]
        if shape['Type'] not in types or saved['Type'] != shape['Type']:
            continue
        lines, reopened = (item.select('TextLine/pt') for item in (shape, saved))
        if len(lines) == 1 and lines[0]['Text'] == '' and not reopened:
            path = lines[0].path
            facts = {path+'/@record': ('record', '', 'TextLine'), path+'/Text': _EMPTY_TEXT}
            if all(left.get(key) == value and key not in right for key, value in facts.items()):
                rules.update(dict.fromkeys(facts, PCB_GEOMETRIC_EMPTY_LINE))
                line_list = path.rsplit('/', 1)[0]+'/@record'
                if left.get(line_list) == ('record', '', 'TextLines') and line_list not in right:
                    rules[line_list] = PCB_GEOMETRIC_EMPTY_LINE
    return rules


def standalone_xml_drawing_omissions(before, after, left, right, owners, projected, *, symbol=False, font_owners=()):
    """Verify reported omissions on a surviving geometric drawing."""
    affected = set(owners).union(font_owners)
    if not affected or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    scope = _STANDALONE_SYMBOL_DRAWING if symbol else _STANDALONE_DRAWING
    changed = defaultdict(set)
    for path in left.keys() | right.keys():
        if left.get(path) == right.get(path) or not (drawing := scope.match(path)):
            continue
        if drawing[0] in affected:
            changed[drawing[0]].add(path)
    rules = {}
    for owner, paths in changed.items():
        body = owner.split('/Shapes[1]/', 1)[0]
        if symbol:
            parents = (body+'/'+field for field in ('@record', 'PartName', 'PartType', 'Type'))
            component = body.rsplit('/Parts[1]/', 1)[0]
            if left.get(component+'/Name') != right.get(component+'/Name'):
                continue
            drawing_type = 'LibrarySymbolDrawing'
            allowed = range(10)
        else:
            parents = (body+'/'+field for field in ('@record', 'Name', 'Name_Unique', 'Type',
                                                   'PatternOrientation', 'OriginX', 'OriginY'))
            drawing_type = 'LibraryPatternDrawing'
            allowed = (1, 2, 3, 4, 5, 6, 8, 9)
        if any(left.get(path) != right.get(path) and path not in projected
               for path in parents):
            continue
        earlier, later = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(later) != 1:
            continue
        shape, saved = earlier[0], later[0]
        if (shape.type != drawing_type or saved.type != shape.type or shape['Type'] != saved['Type']
                or shape['Type'] not in allowed or (symbol and not (shape['Enabled'] and saved['Enabled']))
                or shape.parent.child_count('Shape') != saved.parent.child_count('Shape')):
            continue
        omissions = {}
        if owner in owners:
            lines, reopened = (item.select('TextLine/pt') for item in (shape, saved))
            if lines and not reopened:
                expected = {}
                for line in lines:
                    expected[line.path+'/@record'] = ('record', '', 'TextLine')
                    expected[line.path+'/Text'] = ('text', '', line['Text'])
                table = owner+'/TextLine[1]/@record'
                if left.get(table) == ('record', '', 'TextLines'):
                    expected[table] = left[table]
                if all(left.get(path) == fact and path not in right for path, fact in expected.items()):
                    omissions.update(dict.fromkeys(expected, NON_TEXT_DRAWING_CONTENT))
        if owner in font_owners:
            fonts = {field: value for field in ('FontName', 'FontColor') if (value := shape.get(field))}
            missing = {owner+'/'+field: value for field, value in fonts.items()}
            if (not any(saved.has(field) for field in fonts)
                    and all(path in left and left[path][2] == value and path not in right
                            for path, value in missing.items())):
                omissions.update(dict.fromkeys(missing, COMPONENT_ELIXML_GEOMETRIC_FONT))
        if not paths.difference(omissions, projected):
            rules.update(omissions)
    return rules


def _wire_position_matches(first, old_origin, saved, new_origin):
    relative = first - old_origin
    if abs(relative) > 2 * _BINARY_COORDINATE_LIMIT:
        return False
    projected = _wire_grid(relative)
    # Two wire scalars are divided by 10,000 and recentered by a
    # common offset. Bound those roundings and the decoded grid value,
    # without allowing any error at the scale of a storage increment.
    error = math.ulp(_BINARY_COORDINATE_LIMIT) + (
        math.ulp(saved) + math.ulp(new_origin) + math.ulp(projected)) / 2
    return abs(math.fsum((saved, -new_origin, -projected))) <= error


_ASC_PAD_GRID_IDENTITY = ('@record', 'StringNumber', 'Name', 'PadShape_New', 'SurfacePad', 'Group')
_HOLE_FRAME_IDENTITY = ('@record', 'Enabled', 'Locked', 'Group')
_DIMENSION_FRAME_IDENTITY = ('@record', 'Enabled', 'Type', 'Layer', 'Group', 'Anchor1', 'Anchor2',
                             'Attachment1', 'Attachment2', 'AttachmentContainer1', 'AttachmentContainer2')
_DIMENSION_POSITIONS = ('X1', 'Y1', 'X2', 'Y2', 'XD', 'YD')
_DIMENSION_POSITION_SUFFIXES = tuple('/'+field for field in _DIMENSION_POSITIONS)
_FOOTPRINT_FRAME_MEMBER_FIELDS = (
    ('Pads/Pad', _ASC_PAD_GRID_IDENTITY, ('X', 'Y')),
    ('Holes/Hole', _HOLE_FRAME_IDENTITY, ('X', 'Y')),
    ('Shapes/Shape', ('@record', 'Type', 'Layer', 'Group', 'Pad'), ()),
    ('Shapes/Shape/Points_New/pt', ('@record',), ('X', 'Y')),
    ('Dimensions/Dimension', _DIMENSION_FRAME_IDENTITY, _DIMENSION_POSITIONS),
    ('Model3D', ('@record', 'Type', 'Model3DFile'), ('IPC_XOff', 'IPC_YOff')),
)
_FOOTPRINT_FRAME_POSITION = re.compile(
    rf'(?P<pattern>{_STANDALONE_PATTERN})/(?:Origin[XY]|Model3D\[1\]/IPC_[XY]Off|'
    r'Pads\[1\]/Pad\[\d+\]/[XY]|Holes\[1\]/Hole\[\d+\]/[XY]|'
    r'Shapes\[1\]/Shape\[\d+\]/Points_New\[1\]/pt\[\d+\]/[XY]|'
    r'Dimensions\[1\]/Dimension\[\d+\]/[XY][12D])')
_FOOTPRINT_FRAME_SIZE = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/(?P<field>Width|Height)')
_FOOTPRINT_AUTO_HEIGHT = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Model3D\[1\]/AutoHeight')
_FOOTPRINT_ORIGIN = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Origin(?P<axis>[XY])')
_FOOTPRINT_IPC_POSITION = re.compile(rf'(?P<pattern>{_STANDALONE_PATTERN})/Model3D\[1\]/IPC_(?P<axis>[XY])Off')
_FOOTPRINT_GROUP_POSITION = re.compile(
    rf'(?P<group>(?P<pattern>{_STANDALONE_PATTERN})/Pattern_Groups\[1\]/pt\[(?P<index>[1-9]\d*)\])'
    r'/Position\.(?P<axis>[XY])')
_ASC_BODY_INPUTS = (
    ('Pads/Pad', ('PadWidth_New', 'PadHeight_New', 'PadAngle', 'PadCorner', 'PadShape_X', 'PadShape_Y')),
    ('Pads/Pad/PadPoints_New/pt', ('X', 'Y')),
    ('Holes/Hole', ('Diam',)),
)


def _footprint_model_positions(before, after, left, right):
    owner = before.path
    coords = {axis: {'/Origin'+axis: (before['Origin'+axis], after['Origin'+axis])} for axis in ('X', 'Y')}
    for query, identity, fields in _FOOTPRINT_FRAME_MEMBER_FIELDS:
        earlier, later = before.select(query), after.select(query)
        if len(earlier) != len(later):
            return None
        for old, new in zip(earlier, later, strict=True):
            path = old.path
            if path != new.path or any(left.get(path+'/'+key) != right.get(path+'/'+key) for key in identity):
                return None
            for field in fields:
                axis = field[4] if field.startswith('IPC_') else field[0]
                coords[axis][path[len(owner):]+'/'+field] = old[field], new[field]
    return coords


def _asc_grid_tick(value, origin):
    relative = value - origin
    if abs(relative) <= 2 * _BINARY_COORDINATE_LIMIT:
        return Fraction(str(_wire_grid(relative)))
    return None


def _footprint_group_references(group):
    return {(use.source.path, use.source.type, use.name) for use in group.incoming()}


def _asc_first_group_positions(before, after, printed, paths):
    groups = [footprint.select('Pattern_Groups/pt') for footprint in (before, after, printed)]
    if len({len(rows) for rows in groups}) != 1:
        return
    prefix = before.path
    for index, (old, saved, wire) in enumerate(zip(*groups, strict=True)):
        owner = old.path[len(prefix):]
        if (old.path != saved.path or len(wire.arguments) != 4 or wire.children()
                or wire.values[:2] != ('Y' if old['Enabled'] else 'N', index)
                or type(wire.values[1]) is not int or old['Enabled'] is not saved['Enabled']):
            continue
        positions = [group.get('Position') for group in (old, saved)]
        if any(position is None for position in positions):
            continue
        if _footprint_group_references(old) != _footprint_group_references(saved):
            continue
        for i, axis in enumerate('XY'):
            path = owner+'/Position.'+axis
            old_value, saved_value = (position[i] for position in positions)
            if path in paths and old_value is not None and saved_value is not None:
                try:
                    coordinate, _ = _asc_positional_number(wire, i+2)
                except (TypeError, ValueError):
                    continue
                yield axis, path, old_value, saved_value, coordinate


def _asc_first_frame(before, after, printed, left, right, paths, *, attached, group_paths=()):
    model = _footprint_model_positions(before, after, left, right)
    if model is None:
        return {}, False
    try:
        coords, _ = _footprint_coordinates(printed, attached)
        groups = list(_asc_first_group_positions(before, after, printed, group_paths)) if group_paths else ()
    except (IndexError, LookupError, TypeError, ValueError):
        return {}, False
    owner = before.path
    rules = {}
    verified = 0
    for axis, positions in coords.items():
        values = model[axis]
        if positions.keys() != values.keys():
            continue
        anchor = '/Origin'+axis
        base = positions[anchor][0]
        source_origin = values[anchor][0]
        if any(position - base != _asc_grid_tick(values[path][0], source_origin)
               for path, (position, _) in positions.items()):
            continue
        printed_axis = {path: wire[0] for path, wire in positions.items()}
        saved_axis = {path: pair[1] for path, pair in values.items()}
        if not shared_decode_shift(printed_axis, saved_axis):
            continue
        rule = 'standalone-asc-first-footprint-grid'
        rules.update((owner+path, rule) for path in paths & values.keys())
        verified += 1

        projected = {path: (position, saved) for group_axis, path, old, saved, position in groups
                     if group_axis == axis and position - base == _asc_grid_tick(old, source_origin)}
        if not projected or not shared_decode_shift(
                printed_axis | {path: pair[0] for path, pair in projected.items()},
                saved_axis | {path: pair[1] for path, pair in projected.items()}):
            continue
        for path in projected:
            field = owner+path
            rules[field] = rule
            view = field.rsplit('/', 1)[0]+'/'+axis
            if all(facts.get(view) == ('number', '', facts[field][2]) for facts in (left, right)):
                rules[view] = rule
    return rules, verified == 2


def _asc_first_angles(before, after, printed, left, right, angles, *, attached):
    old_pads, new_pads = (owner.select('Pads/Pad') for owner in (before, after))
    wire_pads = active_pad_rows(printed, attached)
    if len(old_pads) != len(new_pads) or len(old_pads) != len(wire_pads):
        return
    origin = {axis: (before['Origin'+axis], after['Origin'+axis], _asc_named_number(printed, 'Origin'+axis)[0])
              for axis in ('X', 'Y')}
    for old, new, row in zip(old_pads, new_pads, wire_pads, strict=True):
        owner = old.path
        saved = angles.get(owner)
        if saved is None or any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _ASC_PAD_GRID_IDENTITY):
            continue
        try:
            if (row.values[1:3] != (new['StringNumber'], new['Name'])
                    or row.scalar('PadShape_New') != new['PadShape_New']
                    or row.scalar('SurfacePad') != ('Y' if new['SurfacePad'] else 'N')
                    or _asc_named_number(row, 'PadAngle')[0] != Fraction(str(saved))):
                continue
            for i, axis in enumerate(('X', 'Y'), 3):
                first_origin, last_origin, wire_origin = origin[axis]
                position, _ = _asc_positional_number(row, i)
                if (position - wire_origin != _asc_grid_tick(old[axis], first_origin)
                        or not shared_decode_shift({'origin': wire_origin, 'pad': position},
                                                   {'origin': last_origin, 'pad': new[axis]})):
                    break
            else:
                yield owner+'/PadAngle', 'standalone-asc-pad-angle-grid'
        except (IndexError, LookupError, TypeError, ValueError):
            continue


def _asc_first_text_angles(before, after, printed, angles):
    old_shapes, new_shapes = (item.select('Shapes/Shape') for item in (before, after))
    wire = [(row, fields) for row, fields in asc_flat_shapes(printed.one('Shapes')) if row.values[0] > 0]
    if len(old_shapes) != len(new_shapes) or len(old_shapes) != len(wire):
        return
    for old, new, (row, fields) in zip(old_shapes, new_shapes, wire, strict=True):
        angle = angles.get(old.path)
        if angle is None or old['Type'] != 7 or new['Type'] != 7 or row.values[0] != 7:
            continue
        a, b = ([line['Text'] for line in shape.select('TextLine/pt')] for shape in (old, new))
        if a != b or not a or row.values[9] != a[0]:
            continue
        lines, tokens = fields.get('TextLines', ()), fields.get('TextAngle', ())
        if lines:
            if len(lines) != 1 or lines[0].values != (len(a),):
                continue
            if [item.values for item in lines[0].children('pt')] != [(s,) for s in a]:
                continue
        elif len(a) != 1 or not a[0]:
            continue
        if (len(tokens) == 1 and len(tokens[0].arguments) == 1 and not tokens[0].children()
                and _asc_positional_number(tokens[0], 0)[0] == Fraction(str(angle))):
            yield old.path+'/TextAngle', 'standalone-asc-text-angle-grid'


def _asc_first_sizes(before, after, printed, left, right, rules, fields):
    for query, values in _ASC_BODY_INPUTS:
        old, new = ([row.path for row in footprint.select(query)] for footprint in (before, after))
        paths = (owner+'/'+value for owner in old for value in values)
        if old != new or any(left.get(path) != right.get(path) and path not in rules for path in paths):
            return
    earlier, later = (pattern_bounds(footprint) for footprint in (before, after))
    projected = _diptrace_native._standalone_asc_footprint_bounds(after)
    if earlier is None or later is None or projected is None:
        return
    for field in fields:
        path = before.path+'/'+field
        values = (left[path][2], right[path][2])
        if field == 'Width':
            measured = (earlier.right-earlier.left, later.right-later.left)
        else:
            measured = (earlier.bottom-earlier.top, later.bottom-later.top)
        minimum = Fraction(1, 10_000)
        if values != tuple(size if size > 0 else float(minimum) for size in measured):
            continue
        tick = _asc_grid_tick(projected.width if field == 'Width' else projected.height, 0)
        if tick is not None and _asc_named_number(printed, field)[0] == max(minimum, tick):
            yield path, 'standalone-asc-first-footprint-size'


def standalone_asc_footprint_grid(before, after, left, right, load_wire, *, attached):
    """Verify the first saved angles, coordinate frame and derived body sizes."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates, text_angles = defaultdict(dict), defaultdict(dict)
    coordinates, groups, sizes = defaultdict(set), defaultdict(set), defaultdict(set)
    for path in left.keys() & right.keys():
        old, saved = left[path], right[path]
        if old == saved:
            continue
        if (path.endswith(('/PadAngle', '/TextAngle')) and old[:2] == saved[:2] == ('number', 'radians')
                and abs(old[2]) <= _BINARY_COORDINATE_LIMIT and saved[2] == _wire_grid(old[2])):
            owner, _, field = path.rpartition('/')
            if field == 'PadAngle' and (match := _STANDALONE_PAD.fullmatch(owner)):
                candidates[match['pattern']][owner] = saved[2]
            elif field == 'TextAngle' and (match := _STANDALONE_DRAWING.match(path)) and match[0] == owner:
                text_angles[match['pattern']][owner] = saved[2]
        elif old[:2] == saved[:2] == ('number', 'shared length') and (match := _FOOTPRINT_FRAME_POSITION.fullmatch(path)):
            pattern = match['pattern']
            coordinates[pattern].add(path[len(pattern):])
        elif old[:2] == saved[:2] == ('number', 'shared length') and (match := _FOOTPRINT_GROUP_POSITION.fullmatch(path)):
            pattern = match['pattern']
            groups[pattern].add(path[len(pattern):])
        elif old[:2] == saved[:2] == ('number', '') and (match := _FOOTPRINT_FRAME_SIZE.fullmatch(path)):
            sizes[match['pattern']].add(match['field'])
    if not (candidates or text_angles or coordinates or groups or sizes):
        return {}
    try:
        wire = load_wire()
    except (TypeError, ValueError):
        return {}

    rules = {}
    for pattern in candidates.keys() | text_angles.keys() | coordinates.keys() | groups.keys() | sizes.keys():
        try:
            original, reopened, printed = (doc.one(pattern) for doc in (before, after, wire))
            if original['Name'] != reopened['Name'] or printed.values[:1] != (reopened['Name'],):
                continue
            if pattern in candidates:
                rules.update(_asc_first_angles(original, reopened, printed, left, right, candidates[pattern],
                                               attached=attached))
            if pattern in text_angles or pattern in coordinates or pattern in groups or pattern in sizes:
                verified, complete = _asc_first_frame(original, reopened, printed, left, right,
                    coordinates.get(pattern, frozenset()), attached=attached, group_paths=groups.get(pattern, ()))
                rules.update(verified)
                if complete and pattern in text_angles:
                    rules.update(_asc_first_text_angles(original, reopened, printed, text_angles[pattern]))
                if complete and pattern in sizes:
                    rules.update(_asc_first_sizes(original, reopened, printed, left, right, rules, sizes[pattern]))
        except (IndexError, LookupError, TypeError, ValueError):
            continue
    return rules


def standalone_pad_default_membership(before, after, left, right, owners, destination):
    """Account for Standard on exactly the pads the adapter identified."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    rules = {}
    for owner in owners:
        scope = _STANDALONE_PAD.fullmatch(owner)
        path = owner + '/Standard'
        first, saved = left.get(path), right.get(path)
        if (scope is None or first is None or saved is None or first == saved
                or first[:2] != ('boolean', '') or saved[:2] != ('boolean', '')):
            continue
        earlier, later = (document.select(owner) for document in (before, after))
        if len(earlier) != 1 or len(later) != 1:
            continue
        first_pad, saved_pad = earlier[0], later[0]
        if any(first_pad.get(field) != saved_pad.get(field)
               for field in ('StringNumber', 'Name', 'PadShape_New', 'SurfacePad')):
            continue
        first_pattern, saved_pattern = (document.one(scope['pattern']) for document in (before, after))
        if first_pattern.get('Name') != saved_pattern.get('Name'):
            continue
        if destination == 'asc':
            angle, saved_angle = first_pad['PadAngle'], saved_pad['PadAngle']
            if first[2] is True and saved[2] is False and abs(angle) >= .001 and (
                    angle == saved_angle or saved_angle == _wire_grid(angle)):
                rules[path] = 'standalone-asc-rotated-default-pad'
        elif destination == 'lib':
            rules[path] = 'lib-refresh-pad-default-membership'
    return rules


def disabled_library_projection(before, owners, scope=None, *, source_paths=None):
    """Align surviving members with their positions after a confirmed omission."""
    scopes = (scope,) if scope is not None else (_STANDALONE_SYMBOL_MEMBER, _STANDALONE_DIMENSION, _STANDALONE_HOLE)
    paths = {path for path in owners if any(matcher.fullmatch(path) for matcher in scopes)}
    if not paths or isinstance(before, dict):
        return None
    paths = sorted(paths)
    members = [before.one(path) for path in paths]
    if any(member['Enabled'] is not False for member in members):
        return None
    if omit := getattr(before, '_comparison_without_disabled', None):
        projected = omit(paths)
    else:
        projected = before.clone()
        for member in [projected.one(path) for path in paths]:
            member.erase()
    if source_paths is not None:
        omitted = set(paths)
        for collection in {member.parent.path for member in members}:
            survivors = (record.path for record in before.one(collection).children() if record.path not in omitted)
            for record, path in zip(projected.one(collection).children(), survivors, strict=True):
                if (saved_path := record.path) != path:
                    source_paths[saved_path] = path
    return projected


def _disabled_library_omissions(before, left, right, owners, scope, rule):
    projected = disabled_library_projection(before, owners, scope)
    if projected is None:
        return {}
    expected_left, expected_right = before._comparison_delta(projected)
    return {path: rule for path in expected_left.keys() | expected_right.keys()
            if left.get(path) == expected_left.get(path) and right.get(path) == expected_right.get(path)}


def component_disabled_symbol_omissions(before, left, right, owners):
    return _disabled_library_omissions(before, left, right, owners, _STANDALONE_SYMBOL_MEMBER, _COMPONENT_SYMBOL_PROJECTION)


def footprint_disabled_dimension_omissions(before, left, right, owners):
    return _disabled_library_omissions(before, left, right, owners, _STANDALONE_DIMENSION, _FOOTPRINT_DIMENSION_PROJECTION)


def reconstructed_pattern_catalogue(left, right, owners, family, destination):
    """Account for an omitted table when its saved classification providers agree."""
    root = {'pcb': '/Board[1]', 'schematic': '/Schematic[1]'}.get(family)
    if root is None:
        return {}
    owner = root+'/CacheLib[1]/PatternCategories[1]'
    if (owner not in owners or left.get(owner+'/@record') != ('record', '', 'Categories')
            or left.get(owner+'/Category[1]/@record') != ('record', '', 'CatalogCategory')):
        return {}
    prefix = owner+'/'
    if any(path.startswith(prefix) for path in right):
        return {}
    cached = root+'/CacheLib[1]/Slots[1]/'
    placed = root+'/Components[1]/'
    for path in left.keys() | right.keys():
        footprint, separator, field = path.partition('/Pattern[1]/')
        if not separator or not field.startswith('Pattern_Category'):
            continue
        if footprint.startswith(cached):
            # Schematic ASC saves the first footprint for the entire slot.
            if family == 'schematic' and destination == 'asc' and not footprint.endswith('/Definition[1]'):
                continue
        elif not footprint.startswith(placed):
            # Omitted supplemental styles and independent resources have their own comparison.
            continue
        if left.get(path) != right.get(path):
            return {}
    return {path: RECONSTRUCTED_PATTERN_CATALOGUE for path in left if path.startswith(prefix)}


def omitted_schematic_resources(left, right, notices):
    """Account for complete unsupported tables named by a writer warning."""
    rules = {}
    for rule, tables in SCHEMATIC_RESOURCE_OMISSIONS.items():
        owners = notices.get(rule, ())
        for kind, table_type, member, member_type in tables:
            owner = f'/Schematic[1]/CacheLib[1]/{kind}[1]'
            if (owner not in owners or left.get(owner+'/@record') != ('record', '', table_type)
                    or left.get(f'{owner}/{member}[1]/@record') != ('record', '', member_type)):
                continue
            prefix = owner+'/'
            if not any(path.startswith(prefix) for path in right):
                rules.update((path, rule) for path in left if path.startswith(prefix))
    return rules


def schematic_asc_empty_prices(document, absent, present):
    """Account for an empty quote collection created by the schematic ASC reader."""
    return {path: 'schematic-asc-empty-prices' for path, fact in present.items()
            if fact == ('record', '', 'Prices') and path not in absent and _SCHEMATIC_ASC_PRICES.fullmatch(path)
            and not document.one(path.removesuffix('/@record')).child_count()}


def schematic_supplier_default(left, right, owners, format):
    """Account for the standard false default on a reported placed supplier."""
    rules = {}
    for owner in owners:
        supplier = owner + '/Suppliers[1]' if format == 'dch' else owner
        path = supplier + '/MainSupplier'
        match = _SCHEMATIC_MAIN_SUPPLIER.fullmatch(path)
        if match is None or path in left or right.get(path) != ('boolean', '', False):
            continue
        identity = [match['part']+'/'+field for field in ('@record', 'RefDes', 'Name', 'Sheet', 'HiddenId', 'PartNumber')]
        identity.extend(supplier+'/'+field for field in ('@record', 'Supplier'))
        if all(left.get(field) == right.get(field) for field in identity):
            rules[path] = SCHEMATIC_SUPPLIER_DEFAULT
    return rules


def schematic_xml_supplier_preferences(left, right, reported):
    rules = {}
    for path in left.keys() - right.keys():
        if not path.endswith('/MainSupplier') or (match := _SCHEMATIC_MAIN_SUPPLIER.fullmatch(path)) is None:
            continue
        supplier = path.removesuffix('/MainSupplier')
        fact = left[path]
        if fact != ('boolean', '', False) and (fact != ('boolean', '', True) or supplier not in reported):
            continue
        identity = [match['part']+'/'+field for field in ('@record', 'RefDes', 'Name', 'Sheet', 'HiddenId')]
        identity.extend(supplier+'/'+field for field in ('@record', 'PartNumber', 'Manufacturer', 'Pattern', 'Supplier', 'Currency'))
        if all(left.get(field) == right.get(field) for field in identity):
            rules[path] = SUPPLIER_PREFERENCE
    return rules


def schematic_asc_cached_datasheet(before, after, left, right, owners):
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    fields = ('Name', 'PartName', 'RefDes', 'PartType', 'Type')
    scope = _CACHE_SLOTS + '/Definition/Part'
    first, last = ({row.path: tuple(row.get(field) for field in fields) for row in document.select(scope)}
                   for document in (before, after))
    first_counts, last_counts = (Counter(records.values()) for records in (first, last))
    rules = {}
    for owner in owners:
        key = first.get(owner)
        path = owner + '/Datasheet'
        if key is None or key != last.get(owner) or first_counts[key] != 1 or last_counts[key] != 1:
            continue
        previous = left.get(path)
        if previous is not None and previous[:2] == ('text', '') and previous[2] and right.get(path) == _EMPTY_TEXT:
            rules[path] = SCHEMATIC_ASC_CACHED_DATASHEET
            alias = owner + '/ModelNote'
            if left.get(alias) == previous and right.get(alias) == _EMPTY_TEXT:
                rules[alias] = SCHEMATIC_ASC_CACHED_DATASHEET
    return rules


def _elixml_symbol_geometry_key(symbol, length, omitted=()):
    def retained(scope):
        return (member for member in symbol.select(scope)
                if not omitted or member['Enabled'] or member.path not in omitted)

    origin = tuple(length(symbol['Origin_'+axis]) for axis in ('X', 'Y'))
    pins = tuple((pin['Name'], pin['StringNumber'], pin['Type'], pin['Orientation'], pin['ElectricType'],
                  length(pin['X']), length(pin['Y']), length(pin['Length'])) for pin in retained('Pins/Pin'))
    outlines = tuple((shape['Type'], tuple((length(point['X']), length(point['Y']))
                                          for point in shape.select('Points_New/pt')))
                     for shape in retained('Shapes/Shape'))
    return origin, pins, outlines


def _equivalent_component_copies(symbols):
    def facts(symbol):
        component = symbol.parent.parent
        root = component.path

        def position(record):
            path = record.path
            if path == root or path.startswith(root+'/'):
                return path[len(root):]
            return path

        def value(item):
            if isinstance(item, _diptrace_native.Record):
                return ('reference', position(item))
            if isinstance(item, UnresolvedReference):
                return ('unresolved', item.selectors)
            if isinstance(item, tuple):
                return tuple(map(value, item))
            return item

        return position(symbol), tuple(
            (position(row), row.type, {field: value(row[field]) for field in row.field_names() if row.has(field)},
             {(position(use.source), use.name) for use in row.incoming()})
            for row in component.walk(include_self=True)
        )

    first, *copies = symbols
    original = facts(first)
    return all(facts(copy) == original for copy in copies)


def _elixml_verification_owner_matches(keys, source, saved, data, omitted, *, reported):
    if not keys or not data or (units := _standalone_xml_header_units(data)) is None:
        return set()

    def projected(value):
        return units.to_shared(units.from_shared(value))

    def description(symbol):
        if symbol.ordinal == 0:
            component = symbol.parent.parent
            return component.get('Manufacturer'), component.get('Datasheet')
        return symbol.get('SymbolManufacturer'), symbol.get('SymbolDatasheet')

    matched = set()
    for key in keys:
        old, new = source[key], saved[key]
        paths = tuple(row.path for row in old)
        if paths != tuple(row.path for row in new):
            continue
        expected = tuple(_elixml_symbol_geometry_key(row, projected, omitted) for row in old)
        actual = tuple(_elixml_symbol_geometry_key(row, float) for row in new)
        if expected != actual:
            continue
        if len(set(expected)) != len(paths):
            source_descriptions = tuple(map(description, old))
            if source_descriptions != tuple(map(description, new)):
                continue
            peers = defaultdict(list)
            for i, fingerprint in enumerate(zip(expected, source_descriptions, strict=True)):
                peers[fingerprint].append(i)
            if any(not all(old[i].path in reported for i in copies)
                   or not _equivalent_component_copies([old[i] for i in copies])
                   or not _equivalent_component_copies([new[i] for i in copies])
                   for copies in peers.values() if len(copies) > 1):
                continue
        matched.add(key)
    return matched


def xml_verification_omissions(before, after, left, right, notices, destination, *, data=None):
    """Account for the documented XML reset at an unchanged, reported owner."""
    scopes = _XML_VERIFICATION_SCOPES.get(destination)
    if (not scopes or not notices.keys() & XML_VERIFICATION_NOTICES.keys()
            or not hasattr(before, 'select') or not hasattr(after, 'select')):
        return {}
    first, last = ({row.path: row for scope in scopes for row in document.select(scope)} for document in (before, after))
    fields = ('Name', 'PartName', 'RefDes', 'PartType', 'Type')

    def identity(row):
        return row.kind, *(row.get(field) for field in fields)

    def grouped(rows):
        groups = defaultdict(list)
        for row in rows.values():
            groups[identity(row)].append(row)
        return groups

    first_groups, last_groups = grouped(first), grouped(last)
    owner_matches = set()
    if destination == 'elixml':
        reported = notices.get('symbol-verification', ())
        candidates = {identity(first[path]) for path in reported if path in first}
        duplicate_keys = {key for key in candidates if len(first_groups[key]) > 1}
        omitted = notices.get(COMPONENT_DISABLED_SYMBOL_NOTICE, ())
        owner_matches = _elixml_verification_owner_matches(duplicate_keys, first_groups, last_groups, data, omitted,
                                                          reported=reported)
    rules = {}
    for notice, (kind, count) in XML_VERIFICATION_NOTICES.items():
        for owner in notices.get(notice, ()):
            if owner not in first or owner not in last:
                continue
            old, saved = first[owner], last[owner]
            key = identity(old)
            unique_labels = len(first_groups[key]) == len(last_groups[key]) == 1
            if old.kind != kind or identity(saved) != key or (not unique_labels and key not in owner_matches):
                continue
            flags = old.get('Verification')
            if flags is None or len(flags) != count or saved.get('Verification') != (False,)*count:
                continue
            for index, flag in enumerate(flags):
                path = f'{owner}/Verification[{index}]'
                if flag is True and left.get(path) == ('boolean', '', True) and right.get(path) == ('boolean', '', False):
                    rules[path] = 'xml-verification-omission'
    return rules


def xml_footprint_parameter_omissions(before, after, left, right, owners):
    """Verify the warned reset of a footprint's parameter enable switches."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    fields = tuple(f'VariableParameter{index}' for index in range(1, 6))
    rules = {}
    for owner in owners:
        first, last = (doc.select(owner) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        earlier, saved = first[0], last[0]
        if (earlier.kind != 'Pattern' or saved.type != earlier.type
                or any(earlier.get(key) != saved.get(key) for key in ('Name', 'Name_Unique', 'Type'))
                or any(saved.get(field) is not False for field in fields)):
            continue
        a, b = earlier.parent, saved.parent
        if (a.type != b.type or any(a.get(key) != b.get(key) for key in ('Name', 'RefDes', 'UpdateId', 'HiddenId'))):
            continue
        for field in fields:
            path = owner+'/'+field
            if left.get(path) == ('boolean', '', True) and right.get(path) == ('boolean', '', False):
                rules[path] = PATTERN_PARAMETER_OPTIONS
    return rules


def component_symbol_header_omissions(before, after, left, right, owners):
    """Verify that reported header fields alone disappeared from surviving parts."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    scope = '/Library/Components/Component/Parts/Part'
    first, last = ({part.path: part for part in doc.select(scope) if part.path in owners}
                   for doc in (before, after))
    identity = ('Name', 'RefDes', 'PartName', 'PartType', 'Type')
    rules = {}
    for owner in first.keys() & last.keys():
        if any(first[owner].get(field) != last[owner].get(field) for field in identity):
            continue
        for field in ('SymbolName', 'SymbolRefDes'):
            path = owner+'/'+field
            previous = left.get(path)
            if previous is not None and previous[:2] == ('text', '') and path not in right:
                rules[path] = COMPONENT_SYMBOL_HEADER_NOTICE
    return rules


def component_asc_mirrored_header_text(before, after, left, right, accepted, load_asc):
    """Follow a reported ASC header conversion to its mirrored symbol views."""
    scope = '/Library[1]/Components[1]/Component'
    candidates = {path.rsplit('/', 1)[0] for path in accepted if path.startswith(scope+'[')
                  and '/Parts[1]/' not in path and path.endswith(('/Name', '/RefDes'))}
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    written = load_asc().select('/Library/Components/Component')
    earlier, reopened = (doc.select(scope) for doc in (before, after))
    if not len(written) == len(earlier) == len(reopened):
        return {}
    rules = {}
    fields = ('Name', 'RefDes')
    for old, saved, wire in zip(earlier, reopened, written, strict=True):
        if old.path not in candidates:
            continue
        previous, current, parts = (old.select('Parts/Part'), saved.select('Parts/Part'), wire.children('Part'))
        if not parts or not len(parts) == len(previous) == len(current):
            continue
        for first, last, printed in zip(previous, current, parts, strict=True):
            if (len(printed.values) != len(fields)
                    or any(first.get(field) != last.get(field) for field in ('PartName', 'PartType', 'Type', 'Enabled'))
                    or printed.scalar('PartName', '') != last['PartName']):
                continue
            for field, printed_text in zip(fields, printed.values, strict=True):
                owner, path = old.path+'/'+field, first.path+'/'+field
                local = last.get('Symbol'+field)
                expected = saved[field] if last.ordinal == 0 or local is None else local
                if (owner in accepted and printed_text == expected
                        and (first.get('Symbol'+field) == local or first.path+'/Symbol'+field in accepted)
                        and left.get(owner) == left.get(path) and right.get(owner) == right.get(path)
                        and first[field] == old[field] and last[field] == saved[field]):
                    rules[path] = accepted[owner]
    return rules


def standalone_binary_footprint_grid(before, after, left, right):
    """Verify footprint, mask and pad measurements on the binary wire grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = []
    frame_origins = defaultdict(dict)
    blocked = set()
    rules = {}
    for path in left.keys() | right.keys():
        a, b = left.get(path), right.get(path)
        if a == b:
            continue
        length = a is not None and b is not None and a[:2] == b[:2] == ('number', 'shared length')
        if length and abs(a[2]) <= _BINARY_COORDINATE_LIMIT and b[2] == _wire_grid(a[2]):
            if (_STANDALONE_MASK_LENGTH.fullmatch(path)
                    or _standalone_stack_length(path, left, right, _wire_grid, binary=True)
                    or _standalone_binary_pad_length(path, left, right)
                    or _standalone_drawing_stroke(after, path, left, right)
                    or _standalone_binary_local_length(path, left, right)):
                rules[path] = _STANDALONE_BINARY_GRID
                continue
        if (path.endswith('/PadAngle') and a is not None and b is not None
                and a[:2] == b[:2] == ('number', 'radians')):
            owner = path.removesuffix('/PadAngle')
            identity = ('@record', 'StringNumber', 'Name', 'PadShape_New', 'SurfacePad', 'Group')
            if (_STANDALONE_PAD.fullmatch(owner) and abs(a[2]) <= _BINARY_COORDINATE_LIMIT
                    and b[2] == _binary_degree_angle(a[2])
                    and all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in identity)):
                rules[path] = _STANDALONE_BINARY_GRID
            continue
        if ((terminal := _STANDALONE_TERMINAL_ANGLE.fullmatch(path)) is not None
                and _terminal_angle_on_grid(a, b)
                and _same_standalone_stack(terminal['pattern'], terminal['stack'], terminal['pad'] is not None,
                                           terminal['terminal'], left, right, _wire_grid, binary=True)):
            rules[path] = _STANDALONE_BINARY_GRID
            continue
        if length and path.endswith(('/X', '/Y')) and (pad := _STANDALONE_PAD.fullmatch(path[:-2])):
            if all(left.get(pad[0]+'/'+key) == right.get(pad[0]+'/'+key) for key in (*_ASC_PAD_GRID_IDENTITY, 'Sided')):
                candidates.append((path, pad[0], pad['pattern'], a[2], b[2]))
            continue
        if length and path.endswith(('/X', '/Y')) and (hole := _STANDALONE_HOLE.fullmatch(path[:-2])):
            if all(left.get(hole[0]+'/'+key) == right.get(hole[0]+'/'+key) for key in _HOLE_FRAME_IDENTITY):
                candidates.append((path, hole[0], hole[0].rpartition('/Holes[1]/')[0], a[2], b[2]))
            continue
        if length and path.endswith(_DIMENSION_POSITION_SUFFIXES):
            owner = path.rsplit('/', 1)[0]
            if (_STANDALONE_DIMENSION.fullmatch(owner)
                    and all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in _DIMENSION_FRAME_IDENTITY)):
                candidates.append((path, owner, owner.rpartition('/Dimensions[1]/')[0], a[2], b[2]))
            continue
        if length and (ipc := _FOOTPRINT_IPC_POSITION.fullmatch(path)):
            owner = path.rsplit('/', 1)[0]
            if _same_standalone_model(owner, left, right):
                candidates.append((path, owner, ipc['pattern'], a[2], b[2]))
            continue
        if length and (group := _FOOTPRINT_GROUP_POSITION.fullmatch(path)):
            owner = group['group']
            earlier, later = (document.select(owner) for document in (before, after))
            if len(earlier) == len(later) == 1:
                old_group, new_group = earlier[0], later[0]
                if (old_group['Enabled'] is new_group['Enabled']
                        and old_group.parent.child_count('pt') == new_group.parent.child_count('pt')
                        and _footprint_group_references(old_group) == _footprint_group_references(new_group)):
                    candidates.append((path, owner, group['pattern'], a[2], b[2]))
            continue
        if length and (origin := _FOOTPRINT_ORIGIN.fullmatch(path)):
            frame_origins[origin['pattern']][origin['axis']] = path
            continue
        drawing = _STANDALONE_DRAWING.match(path)
        if not drawing:
            continue
        member = path[drawing.end():]
        if a is None or b is None or member in ('/@record', '/Type', '/Pad', '/Group'):
            blocked.add(drawing[0])
        elif length and member.startswith('/Points_New[1]/pt[') and member.endswith(('/X', '/Y')):
            candidates.append((path, drawing[0], drawing['pattern'], a[2], b[2]))
        elif (member == '/TextAngle' and a[:2] == b[:2] == ('number', 'radians')
              and abs(a[2]) <= _BINARY_COORDINATE_LIMIT and b[2] == _binary_degree_angle(a[2])
              and _same_binary_footprint_text(before, after, drawing, left, right)):
            rules[path] = _STANDALONE_BINARY_GRID
    origins = {}
    for path, owner, pattern, first, saved in candidates:
        if owner in blocked or any(left.get(pattern+'/'+key) != right.get(pattern+'/'+key)
                                   for key in ('@record', 'Name', 'Type')):
            continue
        if pattern not in origins:
            earlier, later = (document.select(pattern) for document in (before, after))
            if len(earlier) != 1 or len(later) != 1:
                continue
            origins[pattern] = tuple((earlier[0][field], later[0][field]) for field in ('OriginX', 'OriginY'))
        field = path.rsplit('/', 1)[1]
        old_origin, new_origin = origins[pattern][field.startswith('Y') or field in ('IPC_YOff', 'Position.Y')]
        if _wire_position_matches(first, old_origin, saved, new_origin):
            rules[path] = _STANDALONE_BINARY_GRID
            if field in ('Position.X', 'Position.Y'):
                view = owner+'/'+field[-1]
                if left.get(view) == ('number', '', first) and right.get(view) == ('number', '', saved):
                    rules[view] = _STANDALONE_BINARY_GRID
    for owner, axes in frame_origins.items():
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in ('@record', 'Name', 'Name_Unique', 'Type')):
            continue
        old, new = (document.select(owner) for document in (before, after))
        if len(old) != 1 or len(new) != 1 or pattern_bounds(new[0]) is None:
            continue
        center = _diptrace_native._standalone_binary_footprint_center(old[0])
        if center is None:
            continue
        for axis, path in axes.items():
            measured = center[axis == 'Y']
            if abs(measured) <= _BINARY_COORDINATE_LIMIT and abs(math.fsum((measured, right[path][2]))) <= math.ulp(_BINARY_COORDINATE_LIMIT):
                rules[path] = _STANDALONE_BINARY_GRID
    return rules


def _same_binary_footprint_text(before, after, drawing, left, right):
    owner, pattern = drawing[0], drawing['pattern']
    identity = ('@record', 'Type', 'Locked', 'Layer', 'Group', 'Pad', 'AllLayers', 'TextShow',
                'TextHorz', 'TextVert', 'TextAlign')
    if any(left.get(path) != right.get(path) for path in
           (pattern+'/Name', pattern+'/Name_Unique', *(owner+'/'+field for field in identity))):
        return False
    earlier, later = (document.one(owner) for document in (before, after))
    if earlier['Type'] != 7 or later['Type'] != 7:
        return False
    lines = tuple([line['Text'] for line in row.select('TextLine/pt')] for row in (earlier, later))
    if lines[0] != lines[1]:
        return False
    old, new = (row.select('Points_New/pt') for row in (earlier, later))
    source, saved = (document.one(pattern) for document in (before, after))
    return len(old) == len(new) and all(
        _wire_position_matches(a[axis], source['Origin'+axis], b[axis], saved['Origin'+axis])
        for a, b in zip(old, new, strict=True) for axis in ('X', 'Y'))


def _standalone_binary_pad_length(path, left, right):
    contour = _STANDALONE_CONTOUR_COORDINATE.fullmatch(path)
    terminal = _TERMINAL_CONTOUR.match(path)
    if terminal and re.fullmatch(r'pt\[[1-9]\d*\]/[XY]', path[terminal.end():]):
        stack = terminal['owner']
        member = terminal['table'].removesuffix('/ShapePoints[1]')[len(stack):]
        point = path.rsplit('/', 1)[0]
        return (_same_standalone_stack(terminal['pattern'], stack, terminal['pad'] is not None, member,
                                      left, right, _wire_grid, binary=True)
                and all(left.get(field) == right.get(field) for field in
                        (terminal['table']+'/@record', terminal['table']+'/@order', point+'/@record')))
    member = contour or _STANDALONE_DRILL.fullmatch(path)
    if member is None:
        return False
    pattern, owner = member['pattern'], member['owner']
    individual = member['pad'] is not None
    identity = _ASC_PAD_GRID_IDENTITY + ('Standard', 'Sided') if individual else ('PadShape', 'SurfacePad')
    fields = [pattern+'/@record', pattern+'/Name', *(owner+'/'+field for field in (*identity, 'PadHoleType'))]
    if contour is not None:
        if individual != contour['table'].endswith('_New'):
            return False
        table = owner+'/'+contour['table']+'[1]'
        fields.extend((table+'/@record', table+'/@order', path.rsplit('/', 1)[0]+'/@record'))
    return all(left.get(field) == right.get(field) for field in fields)


def standalone_binary_footprint_extents(before, after, left, right, accounted):
    """Check measured body dimensions after every changed member passes its own proof."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    blocked = set()
    for path in left.keys() | right.keys():
        a, b = left.get(path), right.get(path)
        if a == b or path in accounted:
            continue
        if (match := _STANDALONE_BODY.match(path)) is not None:
            blocked.add(match['owner'])
        elif ((match := _FOOTPRINT_FRAME_SIZE.fullmatch(path)) is not None and a is not None and b is not None
                and a[:2] == b[:2] == ('number', '')):
            candidates[match['pattern']][match['field']] = path
    rules = {}
    for owner in candidates.keys() - blocked:
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in ('@record', 'Name', 'Name_Unique', 'Type')):
            continue
        old, new = (document.select(owner) for document in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        a, b = (pattern_bounds(row) for row in (old[0], new[0]))
        if a is None or b is None:
            continue
        for field, path in candidates[owner].items():
            earlier, saved = (getattr(bounds, field.lower()) for bounds in (a, b))
            if earlier > 0 and saved > 0 and left[path][2] == earlier and right[path][2] == saved:
                rules[path] = 'standalone-binary-measured-footprint-size'
    return rules


def _standalone_drawing_stroke(after, path, left, right):
    match = _STANDALONE_DRAWING.match(path)
    if match is None or path[match.end():] != '/Width' or not hasattr(after, 'select'):
        return False
    owner = match[0]
    owner_name = match['pattern']+'/Name'
    identity = ('@record', 'Type', 'Layer', 'Group', 'Pad', 'AllLayers')
    if left.get(owner_name) != right.get(owner_name) or any(
            left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in identity):
        return False
    shape = after.select(owner)
    return len(shape) == 1 and shape[0]['Type'] > 0 and shape[0]['Type'] != 7


def _same_standalone_model(owner, left, right):
    pattern = owner.removesuffix('/Model3D[1]')
    return (left.get(pattern+'/Name') == right.get(pattern+'/Name')
            and all(left.get(owner+'/'+key) == right.get(owner+'/'+key)
                    for key in ('@record', 'Type', 'Units', 'Model3DFile', 'Model3DFile_Variable')))


def _standalone_binary_local_length(path, left, right):
    if mask := _STANDALONE_CUSTOM_MASK.fullmatch(path):
        return _same_standalone_custom_mask(mask, left, right, _wire_grid)
    if spacing := _STANDALONE_PATTERN_SPACING.fullmatch(path):
        pattern = spacing['pattern']
        identity = ('@record', 'Name', 'Name_Unique', 'Type', 'PatternOrientation', 'Number1', 'Number2', 'LockProperties')
        return all(left.get(pattern+'/'+key) == right.get(pattern+'/'+key) for key in identity)
    if _FOOTPRINT_AUTO_HEIGHT.fullmatch(path):
        return _same_standalone_model(path.rsplit('/', 1)[0], left, right)
    if _STANDALONE_MODEL_OFFSET.fullmatch(path):
        return _same_standalone_model(path.rpartition('/Offset[1]/')[0], left, right)
    if _STANDALONE_HOLE_LENGTH.fullmatch(path):
        owner = path.rsplit('/', 1)[0]
        return all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in _HOLE_FRAME_IDENTITY)
    if path.endswith('/ArrowSize'):
        owner = path.removesuffix('/ArrowSize')
        if _STANDALONE_DIMENSION.fullmatch(owner):
            fields = (*_DIMENSION_FRAME_IDENTITY, 'Locked', 'Units', 'PointerMode')
            pattern = owner.rpartition('/Dimensions[1]/')[0]
            return (all(left.get(owner+'/'+key) == right.get(owner+'/'+key) for key in fields)
                    and all(left.get(pattern+'/'+key) == right.get(pattern+'/'+key) for key in ('@record', 'Name', 'Type')))
    return False


def _terminal_angle_on_grid(before, after):
    return (before is not None and after is not None and before[:2] == after[:2] == ('number', 'angle')
            and abs(before[2]) <= _BINARY_COORDINATE_LIMIT and _wire_grid(before[2]) == after[2])


def _standalone_stack_length(path, left, right, convert, *, binary=False, verified_membership=()):
    match = _STANDALONE_STACK_LENGTH.fullmatch(path)
    if match is None:
        return False
    pattern, stack, terminal = match['pattern'], match['stack'], match['terminal']
    field = match['field']
    if field.startswith('Pad') != (terminal is None):
        return False
    if not terminal and not field.startswith('PadShape_') and field.endswith('_New') != (match['pad'] is not None):
        return False
    return _same_standalone_stack(pattern, stack, match['pad'] is not None, terminal, left, right, convert,
                                  binary=binary, membership_verified=stack+'/Standard' in verified_membership)


def _same_standalone_stack(pattern, stack, placed, terminal, left, right, convert, *, binary=False,
                           membership_verified=False):
    identities = [(pattern, ('@record', 'Name'))]
    if placed:
        fields = ('@record', 'StringNumber', 'Name', 'SurfacePad', 'Sided', 'PadShape_New', 'Group')
        identities.append((stack, fields if membership_verified else (*fields, 'Standard')))
    else:
        identities.append((stack, ('PadShape', 'SurfacePad')))
    if terminal:
        position = stack+terminal
        identities.append((position, ('@record', 'Type')))
        a, b = (facts.get(position+'/Angle') for facts in (left, right))
        if a != b and (not binary or not _terminal_angle_on_grid(a, b)):
            return False
        for axis in ('X', 'Y'):
            a, b = (facts.get(position+'/'+axis) for facts in (left, right))
            if a != b and (a is None or b is None or a[:2] != b[:2] or a[:2] != ('number', 'shared length')
                           or convert(a[2]) != b[2] or convert(b[2]) != b[2]):
                return False
    return all(left.get(owner+'/'+field) == right.get(owner+'/'+field)
               for owner, fields in identities for field in fields)


def _standalone_xml_header_units(data):
    try:
        _, root = next(ET.iterparse(BytesIO(data), events=('start',)))
        return LengthUnits(root.attrib['Units'])
    except (ET.ParseError, KeyError, ValueError, StopIteration):
        return None


def _same_standalone_custom_mask(match, left, right, convert, *, verified_membership=()):
    owner, pattern = match['owner'], match['pattern']
    placed = match['pad'] is not None
    states = (('DisableTopMask', 'DisableBottomMask', 'DisableTopPaste', 'DisableBottomPaste') if placed
              else ('TopMask_State', 'BotMask_State', 'TopPaste_State', 'BotPaste_State'))
    return (-1000. not in (left[match[0]][2], right[match[0]][2])
            and _same_standalone_stack(pattern, owner, placed, None, left, right, convert,
                                       membership_verified=owner+'/Standard' in verified_membership)
            and all(left.get(owner+'/'+field) == right.get(owner+'/'+field) for field in states))


def standalone_xml_length_units(after, left, right, data, *, verified_membership=()):
    """Verify exact display-unit round trips for selected footprint lengths."""
    if not left or not right or (units := _standalone_xml_header_units(data)) is None:
        return {}

    def convert(value):
        return units.to_shared(units.from_shared(value))

    candidates = {}
    for path in left.keys() & right.keys():
        if left[path] == right[path] or left[path][:2] != ('number', 'shared length') or right[path][:2] != left[path][:2]:
            continue
        if _STANDALONE_MASK_LENGTH.fullmatch(path):
            candidates[path] = 'standalone-xml-mask-units'
        elif match := _STANDALONE_CUSTOM_MASK.fullmatch(path):
            saved = right[path][2]
            if convert(saved) == saved and _same_standalone_custom_mask(
                    match, left, right, convert, verified_membership=verified_membership):
                candidates[path] = 'standalone-xml-mask-units'
        elif _standalone_stack_length(path, left, right, convert, verified_membership=verified_membership):
            candidates[path] = 'standalone-xml-pad-stack-units'
        elif _standalone_drawing_stroke(after, path, left, right):
            candidates[path] = 'standalone-xml-drawing-stroke-units'

    return {path: rule for path, rule in candidates.items() if convert(left[path][2]) == right[path][2]
            and (rule == 'standalone-xml-mask-units' or convert(right[path][2]) == right[path][2])}


def _pad_positions(document, table):
    rows = document.select(table+'/Pad')
    if len(rows) < 3 or rows[0].has('Id') or rows[-1].has('Id'):
        return None
    return tuple(pad.get('Id') for pad in rows[1:-1])


def _inherited_pad_selectors(before, after, table, old_positions, new_positions):
    if not table.endswith(_PRIMARY_PAD_TABLE):
        return {}
    slot = table.removesuffix(_PRIMARY_PAD_TABLE)
    old, new = (document.select(slot+'/Definition') for document in (before, after))
    if len(old) != len(new):
        return None
    accepted = {}
    for left, right in zip(old[1:], new[1:]):
        a, b = left.child('Part'), right.child('Part')
        inherited = tuple(part['PartType'] == 0 and not definition.select('Pattern/Pads/Pad')
                          for part, definition in ((a, left), (b, right)))
        if inherited == (False, False):
            continue
        if inherited != (True, True) or a['PartName'] != b['PartName']:
            return None
        earlier, later = a.select('Pins/Pin'), b.select('Pins/Pin')
        if len(earlier) != len(later):
            return None
        for old_pin, new_pin in zip(earlier, later):
            if old_pin.get('Pad') is not None or new_pin.get('Pad') is not None:
                # This rule checks the literal selectors of an unattached
                # secondary. An explicit reference uses the model comparison.
                return None
            old_key, new_key = old_pin['Number'], new_pin['Number']
            selected = old_positions.get(old_key)
            if new_positions.get(new_key) != selected:
                return None
            if selected is not None and old_key != new_key:
                accepted[old_pin.path+'/Number'] = _DCHXML_PAD_KEY
    return accepted


def dchxml_positional_pad_keys(before, after, left, right, *, verified_fields=(), independent_fields=()):
    """Recognize rekeying of the same symbol pads in a model comparison."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(list)
    blocked = set()
    for path in left.keys() | right.keys():
        old, new = left.get(path), right.get(path)
        if old == new:
            continue
        match = _SYMBOL_PAD.fullmatch(path)
        if match:
            table, field = match['table'], match['field']
            if field == '/Id':
                candidates[table].append(path)
            elif field not in _PAD_MASK_FIELDS and path not in verified_fields and path not in independent_fields:
                blocked.add(table)
        for fact in (old, new):
            if fact and fact[0] == 'reference' and (target := _SYMBOL_PAD.fullmatch(fact[2])):
                blocked.add(target['table'])
    rules = {}
    for table, paths in candidates.items():
        if table in blocked:
            continue
        old, new = (_pad_positions(document, table) for document in (before, after))
        if old is None or new is None or len(old) != len(new) or new != tuple(range(1, len(new)+1)):
            continue
        if all(key is None for key in old):
            old = new  # A binary footprint without XML keys uses its pad positions.
        if (any(type(key) is not int or key < 0 for key in old)
                or len(set(old)) != len(old)):
            continue
        inherited = _inherited_pad_selectors(before, after, table,
            {key: position for position, key in enumerate(old)}, {key: position for position, key in enumerate(new)})
        if inherited is None:
            continue
        rules.update(inherited)
        rules.update(dict.fromkeys(paths, _DCHXML_PAD_KEY))
    return rules


def _source_atoms(node):
    return tuple((value.kind, value.unit, value.value) for value in node.arguments)


def _xml_contents(node, omit=(), *, omit_elements=(), omit_paths=()):
    attributes, content = [], []
    for item in node.items:
        if not isinstance(item, SourceElement):
            content.append((item.kind, item.unit, item.value))
        elif omit_paths and item.path in omit_paths:
            continue
        elif xml.syntax_role(item) == 'attribute':
            if item.kind not in omit:
                attributes.append((item.kind, _source_atoms(item)))
        elif item.kind not in omit_elements:
            content.append(_xml_contents(item, omit_paths=omit_paths))
    return node.kind, tuple(sorted(attributes)), tuple(content)


def _xml_attribute(node, name):
    field = node.child(name)
    if field is not None and xml.syntax_role(field) == 'attribute' and len(field.arguments) == 1:
        return field
    return None


def _xml_element_scalar(row, field):
    rows = row.children(field)
    if len(rows) == 1 and len(rows[0].arguments) == len(rows[0].items) == 1:
        return rows[0]
    return None


def _xml_key(node, name):
    field = _xml_attribute(node, name)
    return field.values[0] if field is not None else None


def elixml_unassigned_pad_spelling(before, after):
    old, new = (_xml_key(pin, 'PadId') for pin in (before, after))
    return type(old) is type(new) is int and {old, new} == {-1, 0}


def _xml_same_length(before, after, field, units, *, exact_display=False):
    old, new = (_xml_attribute(row, field) for row in (before, after))
    if old is None or new is None or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (old, new)):
        return False
    previous, current = float(old.values[0]), float(new.values[0])
    if (units[0].units == units[1].units and previous == current
            or units[1].from_shared(units[0].to_shared(previous)) == current):
        return True
    if not exact_display:
        return False
    # Exact printed lengths can differ after conversion through binary64.
    a, b = (Fraction(node.values[0]) * Fraction(str(SHARED_PER_UNIT[unit.units]))
            for node, unit in zip((old, new), units, strict=True))
    return a == b


def _xml_same_position(before, after, units):
    return all(_xml_same_length(before, after, axis, units) for axis in 'XY')


def _same_xml_id(before, after):
    a, b = (_xml_key(node, 'Id') for node in (before, after))
    return type(a) is type(b) is int and a >= 0 and a == b


def _xml_records(node, collection, kind):
    if (owner := node.child(collection)) is None:
        return []
    return owner.children(kind)


def pcb_xml_disabled_loop_attributes(before, after):
    """Find explicit false loop permissions on the same saved net."""
    if any(tree.metadata.get('source_version') != '5.3.5.1' for tree in (before, after)):
        return ()
    scope = '/Source/Board/Nets/Net'
    old, new = (tree.select(scope) for tree in (before, after))
    if len(old) != len(new):
        return ()
    verified = []
    for ordinal, (a, b) in enumerate(zip(old, new, strict=True)):
        earlier, saved = (row.children('AllowLoops') for row in (a, b))
        if len(earlier)+len(saved) != 1:
            continue
        token = _xml_attribute(a if earlier else b, 'AllowLoops')
        if (token is None or token.values[0] is not False
                or not _same_xml_id(a, b) or _xml_key(a, 'Id') != ordinal
                or a.scalar('Name') != b.scalar('Name') or _xml_key(a, 'NetClass') != _xml_key(b, 'NetClass')):
            continue
        pads = a.child('Pads'), b.child('Pads')
        if None not in pads and _xml_contents(pads[0]) == _xml_contents(pads[1]):
            verified.append(token.path)
    return tuple(verified)


def pcb_xml_trace_defaults(before, after):
    """Account for explicit defaults on matching ordinary trace points."""
    scope = '/Source/Board/Nets/Net/Traces/Trace/Points/Point'
    defaults = {'PhaseFwd': 0, 'PhaseBack': 0}
    if all(tree.metadata.get('source_version') == '5.3.5.1' for tree in (before, after)):
        defaults['ViaStyle'] = -1
    flags = {field: fact[2] for field, fact in PCB_TRACE_POINT_DEFAULTS.items()}
    available = before.metadata.get('source_version')
    check_flags = (available in ('4.3.0.5', '4.9.5.0', '5.2.0.1', '5.3.5.1')
                   and available == after.metadata.get('source_version'))
    compared = defaults | flags if check_flags else defaults
    old = {node.path: node for node in before.select(scope)}
    accepted = {}
    shield_profile = available in PCB_XML_TRACE_SHIELD_PROFILES and available == after.metadata.get('source_version')
    for current in after.select(scope):
        previous = old.get(current.path)
        if previous is None:
            continue
        equivalent = []
        for name, value in compared.items():
            earlier, later = previous.child(name), current.child(name)
            if (earlier is None) == (later is None):
                continue
            explicit = _xml_attribute(current if earlier is None else previous, name)
            if explicit is None:
                continue
            saved = explicit.values[0]
            equal = saved is value if type(value) is bool else _number_equals(saved, value)
            if equal:
                equivalent.append(explicit.path)
        if equivalent and _xml_contents(previous, compared) == _xml_contents(current, compared):
            for path in equivalent:
                for suffix in ('', '/@0', '/@content'):
                    accepted[path + suffix] = _PCB_XML_ROUTE_DEFAULTS
        if shield_profile:
            first, last = (node.child('ShieldGroup') for node in (previous, current))
            if (first is None) != (last is None):
                explicit = _xml_attribute(previous if last is None else current, 'ShieldGroup')
                if (explicit is not None and explicit.values == (-1,)
                        and _xml_contents(previous, ('ShieldGroup',)) == _xml_contents(current, ('ShieldGroup',))):
                    old_trace, new_trace = (node.parent.parent for node in (previous, current))
                    old_net, new_net = (node.parent.parent for node in (old_trace, new_trace))
                    if (_same_xml_id(old_net, new_net) and old_net.scalar('Name') == new_net.scalar('Name')
                            and _xml_contents(old_trace, omit_elements=('Points',))
                            == _xml_contents(new_trace, omit_elements=('Points',))):
                        for suffix in ('', '/@0', '/@content'):
                            accepted[explicit.path+suffix] = PCB_XML_TRACE_SHIELD_RULE
    return accepted


def pcb_xml_zero_pad_delays(before, after):
    scope = '/Source/Board/Components/Component/Pads/Pad'
    old = {node.path: node for node in before.select(scope)}
    accepted = {}
    for current in after.select(scope):
        previous = old.get(current.path)
        if previous is None or not _same_xml_id(previous, current):
            continue
        first, last = (pad.parent.parent for pad in (previous, current))
        if not _same_xml_id(first, last) or first.scalar('RefDes') != last.scalar('RefDes'):
            continue
        name = 'SignalDelay'
        earlier, later = (pad.children(name) for pad in (previous, current))
        if len(earlier) + len(later) != 1:
            continue
        explicit = _xml_attribute(previous if earlier else current, name)
        if (explicit is not None and _number_equals(explicit.values[0], 0)
                and _xml_contents(previous, (name,)) == _xml_contents(current, (name,))):
            accepted.update((explicit.path + suffix, 'pcb-xml-zero-pad-delay') for suffix in ('', '/@0', '/@content'))
    return accepted


def pcb_xml_reference_inactive_neck_default(before, after, left, right, input_delta):
    """Account for the native zero length on an ordinary class with no neck settings."""
    scope = '/Source/Board/NetClasses/NetClass/LayProperties/LayProperty'
    old = {node.path: node for node in before.select(scope)}
    name = 'Neck_MaxLength'
    inactive = (name, 'Neck_Width', 'Neck_DifClearance')
    rule = 'pcb-xml-reference-inactive-neck-default'
    source, output = input_delta
    modeled, serialized = {}, {}
    for current in after.select(scope):
        previous = old.get(current.path)
        if previous is None or any(previous.children(field) for field in inactive):
            continue
        field = _xml_attribute(current, name)
        if (field is None or not _number_equals(field.values[0], 0) or len(current.children(name)) != 1
                or any(current.children(other) for other in inactive[1:])):
            continue
        first, last = (row.parent.parent for row in (previous, current))
        if (not _same_xml_id(first, last) or first.scalar('Name') != last.scalar('Name')
                or _xml_key(first, 'Type') != 'Normal' or _xml_key(last, 'Type') != 'Normal'
                or _xml_key(first, 'AllLayers') != _xml_key(last, 'AllLayers')
                or (previous.scalar('LayerName') or '') != (current.scalar('LayerName') or '')):
            continue
        path = current.path.removeprefix('/Source[1]')+'/'+name
        if (left.get(path) == ('number', 'shared length', -1.) and right.get(path) == ('number', 'shared length', 0.)
                and source.get(path) == output.get(path)):
            modeled[path] = rule
            serialized.update((field.path + suffix, rule) for suffix in ('', '/@0', '/@content'))
    return modeled, serialized


def _pcb_asc_trace_layout(tree):
    header = tree.root.child('Source')
    return header is not None and header.values[:2] == ('DipTrace-PCBN', 53)


def pcb_asc_pad_endpoint_slots(before, after):
    """Account for the unused point column of an otherwise identical pad endpoint."""
    if not all(_pcb_asc_trace_layout(tree) for tree in (before, after)):
        return {}

    def integer(owner, name):
        node = _asc_scalar(owner, name)
        if node is not None and type(node.values[0]) is int and not node.arguments[0].unit:
            return node.values[0]
        return None

    rules = {}
    for _, first, last in _pcb_asc_net_pairs(before, after):
        if integer(first, 'Number') is None or integer(last, 'Number') is None:
            continue
        for a, b in _pcb_asc_paired_rows(first.child('Lines'), last.child('Lines'), 'Line'):
            key = integer(a, 'OldNumber')
            if key is None or key < 0 or key != integer(b, 'OldNumber') or a.path != b.path:
                continue
            for side, pad_field, point_field in ((1, 'ConnectL1', 'ConnectP1'), (2, 'ConnectP2', 'ConnectL2')):
                fields = (f'ConnectMode{side}', f'Connect{side}', pad_field)
                old, new = (tuple(integer(node, name) for name in fields) for node in (a, b))
                mode, component, pad = old
                if old != new or mode != 0 or component is None or component < 0 or pad is None or pad <= 0:
                    continue
                if {integer(a, point_field), integer(b, point_field)} == {-1, 0}:
                    rules[b.child(point_field).path+'/@0'] = 'pcb-asc-unused-pad-endpoint-point'
    return rules


_PCB_ASC_VIA_RING = 'pcb-asc-via-ring-grid'
_PCB_ASC_VIA_STYLE_PRECISION = 'pcb-asc-via-style-precision'
_PCB_ASC_UNUSED_DIRECTION = 'pcb-asc-unused-incoming-direction'


def _pcb_asc_via_styles(tree):
    """Keep the saved table ordinal and the copper layers it resolves to."""
    boards = tree.select('/Board')
    if len(boards) != 1:
        return ()
    via_tables, layer_tables = (boards[0].children(field) for field in ('ViaStyles', 'Layers'))
    if len(via_tables) != 1 or len(layer_tables) != 1:
        return ()
    layers = []
    for row in layer_tables[0].children():
        number = _asc_scalar(row, 'Number')
        if (row.kind != 'Name' or len(row.arguments) != 1 or number is None
                or number.arguments[0].unit or type(number.values[0]) is not int):
            return ()
        layers.append((row.values[0], number.values[0]))
    if len(set(layers)) != len(layers):
        return ()
    styles = []
    for row in via_tables[0].children():
        styles.append(None)
        if row.kind != 'ViaStyle' or row.children() or len(row.arguments) != 6:
            continue
        name, through, size, drill, first, last = row.arguments
        if (name.kind != 'string' or through.value not in ('Y', 'N')
                or any(atom.unit for atom in row.arguments)
                or any(atom.kind != 'number' for atom in (size, drill, first, last))
                or type(first.value) is not int or type(last.value) is not int
                or not 0 <= first.value < last.value < len(layers)
                or not 0 <= drill.value < size.value):
            continue
        styles[-1] = row.values, layers[first.value], layers[last.value]
    return styles


def _matching_asc_via_style_rows(before, after, layouts):
    a, b = (tree.select('/Board/ViaStyles/ViaStyle') for tree in (before, after))
    earlier, written = layouts
    if not len(a) == len(b) == len(earlier) == len(written):
        return
    for key, (old, new, first, last) in enumerate(zip(a, b, earlier, written, strict=True)):
        if (first is not None and last is not None and old.path == new.path and first[1:] == last[1:]
                and old.values[:2] == new.values[:2] and old.values[4:] == new.values[4:]):
            yield key, old, new


def pcb_asc_via_style_precision(before, after, left, right, input_delta):
    """Verify the editor's size and drill print for the same authored via style."""
    layouts = tuple(_pcb_asc_via_styles(tree) for tree in (before, after))
    modeled, serialized = {}, {}
    for _, old, new in _matching_asc_via_style_rows(before, after, layouts):
        if not _pcb_owner_unchanged(left, right, input_delta, new.path, ('@record', 'Name', 'SpanFrom', 'SpanTo')):
            continue
        for column, field in ((2, 'Size'), (3, 'HoleSize')):
            path = new.path + '/' + field
            if _pcb_asc_printed_length(path, old.arguments[column], new.arguments[column], left, right, input_delta,
                                       positive=column == 2):
                modeled[path] = serialized[new.path+f'/@{column}'] = _PCB_ASC_VIA_STYLE_PRECISION
    return modeled, serialized


def _pcb_asc_ring_on_grid(first, last, size, drill):
    step = _PCB_ASC_LENGTH_STEP
    expected = (Fraction(size) - Fraction(drill)) / 2
    for token in (first, last):
        if token.kind != 'number' or token.unit:
            return False
        value = Fraction(token.value)
        if not any((value/grid).denominator == 1 and 2*abs(value-expected) <= grid
                   for grid in (step, step/10)):
            return False
    return True


def _pcb_asc_net_via_copies(first, last, styles):
    rings, diameters, spans = (tuple(_asc_scalar(net, field) for net in (first, last))
                              for field in ('ViaRing', 'ViaSize', 'ThroughVia'))
    if None in rings or first.path != last.path:
        return {}
    for diameter, span, (_, through, size, _, _, _) in zip(diameters, spans, styles, strict=True):
        if (diameter is None or diameter.arguments[0].kind != 'number' or diameter.arguments[0].unit
                or diameter.values != (size,) or span is None or span.values != (through,)):
            return {}
    rules = {}
    if diameters[0].values != diameters[1].values:
        rules[diameters[1].path+'/@0'] = _PCB_ASC_VIA_STYLE_PRECISION
    _, _, size, drill, _, _ = styles[1]
    if rings[0].values != rings[1].values and _pcb_asc_ring_on_grid(
            rings[0].arguments[0], rings[1].arguments[0], size, drill):
        rules[rings[1].path+'/@0'] = _PCB_ASC_VIA_RING
    return rules


def _pcb_asc_same_trace_owner(first, last, accepted):
    if first.path != last.path:
        return False
    for field in ('OldNumber', 'ConnectMode1', 'ConnectMode2',
                  'Connect1', 'ConnectL1', 'ConnectP1', 'Connect2', 'ConnectL2', 'ConnectP2'):
        a, b = (_asc_scalar(line, field) for line in (first, last))
        if any(node is None or node.arguments[0].unit or type(node.values[0]) is not int for node in (a, b)):
            return False
        if a.values != b.values and accepted.get(b.path+'/@0') != 'pcb-asc-unused-pad-endpoint-point':
            return False
    if first.scalar('OldNumber') < 0:
        return False
    tables = [line.children('Points') for line in (first, last)]
    if any(len(rows) != 1 for rows in tables):
        return False
    a, b = (rows[0] for rows in tables)
    return (not a.arguments and not b.arguments and len(a.children()) == len(a.children('pt'))
            == len(b.children('pt')) == len(b.children()))


def _pcb_asc_trace_via_copies(previous, current, styles, key):
    if previous.children() or current.children():
        return {}
    for row, (_, through, size, drill, first, last) in zip((previous, current), styles, strict=True):
        for column, value in ((5, size), (8, through), (10, key), (11, drill), (12, first), (13, last)):
            atom = row.arguments[column]
            if (atom.value != value or atom.unit or column != 8 and atom.kind != 'number'
                    or column in (10, 12, 13) and type(atom.value) is not int):
                return {}
    rules = {column: _PCB_ASC_VIA_STYLE_PRECISION for column in (5, 11)
             if previous.values[column] != current.values[column]}
    _, _, size, drill, _, _ = styles[1]
    if _pcb_asc_ring_on_grid(previous.arguments[6], current.arguments[6], size, drill):
        rules[6] = _PCB_ASC_VIA_RING
    return rules


def _pcb_asc_without_incoming_direction(earlier, written, previous_written, saved, verified):
    """Verify an unused direction on the first point or an exact repeat."""
    for row in (earlier, written):
        if (row.children() or len(row.arguments) != 22 or row.values[9] != 'N'
                or any(atom.kind != 'number' or atom.unit for atom in row.arguments[:4])
                or type(row.values[2]) is not int
                or type(row.values[3]) is not int or row.values[3] not in range(5)):
            return False
    if 0 not in (earlier.values[3], written.values[3]):
        return False
    if written.path.endswith('/pt[1]'):
        return True
    points, _, ordinal = written.path.rpartition('/pt[')
    previous_path = f'{points}/pt[{int(ordinal[:-1])-1}]'
    if previous_written is None or previous_written.path != previous_path or previous_path not in saved:
        return False
    previous_earlier = saved[previous_path]
    for point, entry in ((previous_earlier, earlier), (previous_written, written)):
        if (point.children() or len(point.arguments) != 22 or point.values[9] != 'N'
                or any(atom.kind != 'number' or atom.unit for atom in point.arguments[:3])
                or type(point.values[2]) is not int
                or point.values[:2] != entry.values[:2]):
            return False
    return (previous_earlier.values[2] == previous_written.values[2]
            and all(a == b or verified.get(previous_path+f'/@{axis}') == _PCB_ASC_TRACE_PRECISION
                    for axis, (a, b) in enumerate(zip(previous_earlier.values[:2], previous_written.values[:2]))))


def _pcb_asc_static_via_pad(component, size, drill):
    tables = component.children('Pads')
    if len(tables) != 1 or tables[0].arguments:
        return None
    pads = tables[0].children()
    if len(pads) != 3 or any(row.kind != 'Pad' or len(row.arguments) != 5
                            or row.values[0] != index for index, row in enumerate(pads)):
        return None
    first, active, last = pads
    if any(row.scalar('Number') not in (-1, 0) for row in (first, last)):
        return None
    expected = {'Number': 1, 'PadWidth': size, 'PadHeight': size, 'PadHole': drill, 'PadHoleH': drill,
                'PadShape': 0, 'SurfacePad': 'N', 'Sided': 'N'}
    for field, value in expected.items():
        declaration = _asc_scalar(active, field)
        if (declaration is None or declaration.values != (value,) or declaration.arguments[0].unit
                or not isinstance(value, str) and declaration.arguments[0].kind != 'number'):
            return None
    if any(section.arguments or section.children() for section in active.children('BlindLayer')):
        return None
    return active


def _pcb_asc_static_via_templates(before, after, styles):
    if not styles:
        return {}
    scope = '/Board/Components/Component'
    original, written = (tree.select(scope) for tree in (before, after))
    if len(original) != len(written):
        return {}
    rules = {}
    identity = ('Type', 'Number', 'ViaStyle', 'Pattern', 'X', 'Y', 'Angle', 'ConnectedLayer', 'Group', 'BottomSide')
    for first, last in zip(original, written, strict=True):
        if first.scalar('Type') != 16 or first.values != last.values or first.path != last.path:
            continue
        key, number = (first.scalar(field) for field in ('ViaStyle', 'Number'))
        if (type(key) is not int or key not in styles or type(number) is not int or number < 0
                or any(row.scalar('Enabled', 'Y') != 'Y' for row in (first, last))
                or any(first.scalar(field) != last.scalar(field) for field in identity)):
            continue
        _, through, size, drill, _, _ = styles[key]
        if through != 'Y':
            continue
        pads = [_pcb_asc_static_via_pad(row, size, drill) for row in (first, last)]
        if (None in pads or pads[0].values != pads[1].values
                or any(pads[0].scalar(field) != pads[1].scalar(field) for field in ('NetNumber', 'Group'))):
            continue
        widths = [[_asc_scalar(row, field) for field in ('PadWidth', 'PadHeight')] for row in (first, last)]
        if any(node is None or node.arguments[0].kind != 'number' or node.arguments[0].unit
               for fields in widths for node in fields):
            continue
        declared = {tuple(node.values[0] for node in fields) for fields in widths}
        if declared == {(0, 0), (size, size)}:
            rules.update((node.path+'/@0', 'pcb-asc-static-via-template-size') for node in widths[1])
    return rules


def pcb_asc_routing_fields(before, after, *, point_rules=None):
    """Account for verified routing and via copies in the saved design."""
    if not all(_pcb_asc_trace_layout(tree) for tree in (before, after)):
        return {}
    point_rules = point_rules or {}
    scope = '/Board/Nets/Net/Lines/Line/Points/pt'
    via_selector, via_span = 10, slice(12, 14)
    pair_selector, pair_subpoint = 15, 18
    unassigned_spans = {(-1, -1), (0, 0), (0, 1)}
    unpaired = {net.path for _, net in _matching_unpaired_pcb_nets(before, after, asc=True)}
    unused = 'pcb-asc-unused-route-selector'
    old = {node.path: node for node in before.select(scope)}
    layouts = tuple(_pcb_asc_via_styles(tree) for tree in (before, after))
    via_styles = {index: a[0] for index, (a, b) in enumerate(zip(*layouts)) if a is not None and a == b}
    via_copies = {key: (style, style) for key, style in via_styles.items()}
    for key, first, last in _matching_asc_via_style_rows(before, after, layouts):
        if first.values != last.values and all(
                first.values[column] == last.values[column]
                or point_rules.get(last.path+f'/@{column}') == _PCB_ASC_VIA_STYLE_PRECISION for column in (2, 3)):
            via_copies[key] = first.values, last.values
    rules = _pcb_asc_static_via_templates(before, after, via_styles)
    matched_nets = set()
    for _, first, last in _pcb_asc_net_pairs(before, after):
        key = first.scalar('Number')
        if type(key) is not int or key < 0 or first.path != last.path:
            continue
        matched_nets.add(last.path)
        if 0 in via_copies:
            rules.update(_pcb_asc_net_via_copies(first, last, via_copies[0]))
        if last.path in unpaired:
            for old_line, new_line in _pcb_asc_paired_rows(first.child('Lines'), last.child('Lines'), 'Line'):
                a, b = (_asc_scalar(line, 'PairLine_Link') for line in (old_line, new_line))
                if (a is not None and b is not None
                        and all(node.arguments[0].kind == 'number' and not node.arguments[0].unit for node in (a, b))
                        and _unused_xml_index_spellings(a.values[0], b.values[0])
                        and _pcb_asc_same_trace_owner(old_line, new_line, point_rules)):
                    rules[b.path+'/@0'] = 'pcb-unpaired-route-index'
    trace_matches = {}
    prior_written = None
    for current in after.select(scope):
        predecessor, prior_written = prior_written, current
        path = current.path
        previous = old.get(path)
        if previous is None or len(previous.arguments) != 22 or len(current.arguments) != 22:
            continue
        earlier, later = _source_atoms(previous), _source_atoms(current)
        if earlier == later:
            continue
        old_values, new_values = previous.values, current.values
        old_span, new_span = old_values[via_span], new_values[via_span]
        slots = {}
        key = old_values[via_selector]
        via_changed = (any(earlier[i] != later[i] for i in (5, 6, 11)) and type(key) is int
                       and key == new_values[via_selector] and key in via_copies)
        direction_changed = earlier[3] != later[3]
        net, _, _ = path.partition('/Lines[')
        if (via_changed or direction_changed) and net in matched_nets:
            trace = path.rsplit('/Points[', 1)[0]
            if trace not in trace_matches:
                trace_matches[trace] = _pcb_asc_same_trace_owner(previous.parent.parent, current.parent.parent, point_rules)
            if trace_matches[trace]:
                if via_changed:
                    slots.update(_pcb_asc_trace_via_copies(previous, current, via_copies[key], key))
                if direction_changed and _pcb_asc_without_incoming_direction(previous, current, predecessor, old, point_rules):
                    slots[3] = _PCB_ASC_UNUSED_DIRECTION
        if (old_values[via_selector] == new_values[via_selector] == -1
                and old_span in unassigned_spans and new_span in unassigned_spans
                and all(type(value) is int for value in (*old_span, *new_span))):
            slots.update({index: unused for index in range(via_span.start, via_span.stop)})
        if (old_values[pair_selector] == new_values[pair_selector] == -1
                and {old_values[pair_subpoint], new_values[pair_subpoint]} == {-1, 0}):
            slots[pair_subpoint] = unused
        elif net in unpaired and _pcb_unused_pair_index_change(
                (old_values[pair_selector], old_values[pair_subpoint]), (new_values[pair_selector], new_values[pair_subpoint])):
            slots[pair_selector] = slots[pair_subpoint] = 'pcb-unpaired-route-index'
        if not slots or any(x != y and point_rules.get(path+f'/@{index}') not in (_PCB_ASC_TRACE_PRECISION, _PCB_ASC_PHASE_PRECISION)
                            for index, (x, y) in enumerate(zip(earlier, later)) if index not in slots):
            continue
        for index, rule in slots.items():
            x, y = earlier[index], later[index]
            if x != y and (rule in (_PCB_ASC_VIA_RING, _PCB_ASC_VIA_STYLE_PRECISION) or all(
                    kind == 'number' and not unit and type(value) is int for kind, unit, value in (x, y))):
                rules[path + f'/@{index}'] = rule
    return rules


def _pcb_unpaired_nets(tree, asc):
    def key(node, field):
        if len(node.children(field)) != 1:
            return None
        atom = node.child(field) if asc else _xml_attribute(node, field)
        if atom is None or atom.children() or len(atom.arguments) != 1:
            return None
        value = atom.values[0]
        return value if type(value) is int and value >= 0 else None

    boards = tree.select('/Board' if asc else '/Source/Board')
    if len(boards) != 1:
        return {}
    board = boards[0]
    if len(board.children('Nets')) != 1:
        return {}
    paired = set()
    for collection, kind in (('DifferentialPairs', 'DifferentialPair'),
                             ('RemovedDifferentialPairs', 'RemovedDifferentialPair')):
        tables = board.children(collection)
        if len(tables) > 1:
            return {}
        if tables:
            for pair in tables[0].children():
                positive, negative = key(pair, 'PosNet'), key(pair, 'NegNet')
                if pair.kind != kind or positive is None or negative is None:
                    return {}
                paired.update((positive, negative))
    result, seen = {}, set()
    for net in board.select('Nets/Net'):
        index = key(net, 'Number' if asc else 'Id')
        if index is None or index in seen:
            return {}
        seen.add(index)
        if index not in paired:
            name = net.values[:1] if asc else net.scalar('Name')
            result[net.path] = (index, name, net)
    return result


def _pcb_unused_pair_index_change(old, new):
    if old == new or any(type(value) is not int for value in (*old, *new)):
        return False
    unassigned = {(-1, 0), (-1, -1)}
    return (max(old[0], new[0]) >= 0
            and all(value in unassigned or (value[0] >= 0 and value[1] == 0) for value in (old, new)))


def _matching_unpaired_pcb_nets(before, after, *, asc):
    earlier, later = (_pcb_unpaired_nets(tree, asc) for tree in (before, after))
    for path in earlier.keys() & later.keys():
        old_index, old_name, old_net = earlier[path]
        new_index, new_name, new_net = later[path]
        if (old_index, old_name) == (new_index, new_name):
            yield old_net, new_net


def _pcb_unused_xml_endpoint_indices(before, after):
    accepted = {}
    for side in ('1', '2'):
        mode, owner, member, vertex = ('Connected'+side, 'Object'+side, 'SubObject'+side, 'Point'+side)
        identity = tuple(_xml_key(before, name) for name in (mode, owner, member))
        if identity != tuple(_xml_key(after, name) for name in (mode, owner, member)):
            continue
        kind, component, pad = identity
        if type(component) is not int or type(pad) is not int:
            continue
        if not (kind == 'Pad' and component >= 0 and pad >= 0 or kind == 'Free' and component == pad == -1):
            continue
        original, saved = (_xml_attribute(row, vertex) for row in (before, after))
        if original is not None and saved is not None and _unused_xml_index_spellings(original.values[0], saved.values[0]):
            accepted[saved.path + '/@0'] = 'pcb-xml-unused-endpoint-index'
    return accepted


def _unused_xml_index_spellings(before, after):
    return type(before) is type(after) is int and {before, after} == {-1, 0}


def pcb_xml_unpaired_route_indices(before, after, *, printed_positions=()):
    """Account for inactive pair and endpoint slots on matched ordinary routes."""
    versions = tuple(tree.metadata.get('source_version') for tree in (before, after))
    if any(version not in ('4.3.0.5', '4.9.5.0', '5.3.5.1') for version in versions):
        return {}
    same_profile = versions[0] == versions[1]
    legacy_clear_profile = versions == ('4.3.0.5', '4.3.0.5') or set(versions) == {'4.3.0.5', '5.3.5.1'}
    fields = ('PairPoint', 'PairSubPoint')
    accepted = {}
    for old_net, new_net in _matching_unpaired_pcb_nets(before, after, asc=False):
        previous = {node.path: node for node in old_net.select('Traces/Trace')}
        for route in new_net.select('Traces/Trace'):
            old_route = previous.get(route.path)
            if old_route is None:
                continue
            same_trace = _same_xml_id(old_route, route)
            if same_trace and same_profile:
                accepted.update(_pcb_unused_xml_endpoint_indices(old_route, route))
            earlier = {node.path: node for node in old_route.select('Points/Point')}
            for current in route.select('Points/Point'):
                old = earlier.get(current.path)
                if old is None:
                    continue
                members = [tuple(_xml_attribute(row, field) for field in fields) for row in (old, current)]
                if any(field is None for pair in members for field in pair):
                    continue
                a, b = (tuple(field.values[0] for field in pair) for pair in members)
                if (same_trace and _same_xml_id(old, current) and type(a[0]) is type(b[0]) is int
                        and a[0] == b[0] == -1 and _unused_xml_index_spellings(a[1], b[1])):
                    accepted[members[1][1].path + '/@0'] = 'pcb-unpaired-route-index'
                    continue
                if not _pcb_unused_pair_index_change(a, b):
                    continue
                legacy, cleared = (a, b) if versions[0] == '4.3.0.5' else (b, a)
                legacy_clear = (legacy_clear_profile and same_trace and _same_xml_id(old, current)
                                and legacy[0] >= 0 and cleared == (-1, -1))
                measured = tuple(name for name in ('X', 'Y', 'Width')
                                 if (attr := _xml_attribute(current, name)) is not None
                                 and attr.path+'/@0' in printed_positions)
                if (versions == ('5.3.5.1', '5.3.5.1') or legacy_clear) and (
                    _xml_contents(old, (*fields, *measured)) == _xml_contents(current, (*fields, *measured))
                ):
                    for previous_value, current_value, field in zip(a, b, members[1], strict=True):
                        if previous_value != current_value:
                            accepted[field.path + '/@0'] = 'pcb-unpaired-route-index'
    return accepted


def pcb_serialized_projection(before, after, proofs, values):
    """Verify textual changes covered by the preceding DIP save."""
    asc = after.metadata.get('source_format') == 'asc'
    root = _PCB_BOARD if asc else '/Source[1]'+_PCB_BOARD
    accepted = {}

    def added_nodes(path):
        return after.select(path) if not before.select(path) else []

    def added_value(path, expected, kinds):
        candidate = added_nodes(path)
        if len(candidate) == 1 and not candidate[0].children():
            values = candidate[0].values
            if len(values) == 1 and type(values[0]) in kinds and values[0] == expected:
                return candidate[0]
        return None

    def add_facts(node, rule):
        for row in node.walk(include_self=True):
            accepted[row.path] = accepted[row.path+'/@content'] = rule
            for index in range(len(row.arguments)):
                accepted[row.path+f'/@{index}'] = rule

    for field in _PCB_MASK_FIELDS:
        rule = proofs.get(_PCB_SETTINGS+'/'+field)
        if rule == _PCB_MASK_DEFAULTS:
            path = root+'/Settings[1]/'+field+'[1]'
            if (node := added_value(path, 0, (int, float, Decimal))) is not None:
                add_facts(node, rule)

    for field in _PCB_PANEL_FIELDS:
        rule = proofs.get(_PCB_LAYER_PANEL+'/'+field)
        if rule != _PCB_PANEL_DEFAULTS:
            continue
        path = root+('/LayerPanel_'+field if asc else '/Settings[1]/LayerPanel[1]/'+field)+'[1]'
        expected = 'Y' if asc else True
        if (node := added_value(path, expected, (type(expected),))) is not None:
            add_facts(node, rule)

    if proofs.get(_PCB_PROJECT_DIR) == _PCB_EMPTY_PROJECT_DIR:
        path = root+('/ProjectDir[1]' if asc else '/Settings[1]/ProjectDir[1]')
        nodes = added_nodes(path)
        if len(nodes) == 1 and not nodes[0].children() and nodes[0].values == (('',) if asc else ()):
            add_facts(nodes[0], _PCB_EMPTY_PROJECT_DIR)

    if asc and proofs.get(root+'/CacheLib[1]/@record') == PCB_DIP_EMPTY_CACHE:
        caches = added_nodes(root+'/CacheLib[1]')
        if len(caches) == 1 and not caches[0].arguments:
            tables = caches[0].children()
            layout = ('cl_Categories', 'cl_Subfolders', 'cl_Components', 'Design_Cache_Specific')
            if (tuple(table.kind for table in tables) == layout
                    and not any(table.children() for table in tables)
                    and all(len(table.arguments) == 1 and not table.arguments[0].unit and
                            type(table.values[0]) is int and table.values[0] == 0 for table in tables[:2])
                    and not any(table.arguments for table in tables[2:])):
                add_facts(caches[0], PCB_DIP_EMPTY_CACHE)

    clearance_owners = {path.removesuffix('/PlacementClearance') for path, rule in proofs.items()
                        if rule == _PCB_CLEARANCE_DEFAULT} if asc else set()
    if clearance_owners:
        old_components = {node.path: node for node in before.select('/Board/Components/Component')
                          if node.path in clearance_owners}
        for new in after.select('/Board/Components/Component'):
            old = old_components.get(new.path)
            if old is None or old.values != new.values or old.children('PlacementClearance'):
                continue
            first, saved = (_asc_scalar(row, 'Number') for row in (old, new))
            if first is None or saved is None or first.values != saved.values:
                continue
            field = _asc_scalar(new, 'PlacementClearance')
            if field is not None and _number_equals(field.values[0], -1) and not field.arguments[0].unit:
                add_facts(field, _PCB_CLEARANCE_DEFAULT)
                if _order_with_insertions(old, new, accepted):
                    accepted[new.path+'/@content'] = 'pcb-dip-reproduced-default-order'

    if not asc and proofs.get(_PCB_LAYER_PANEL+'/@record') == _PCB_PANEL_DEFAULTS:
        panel = added_nodes(root+'/Settings[1]/LayerPanel[1]')
        if len(panel) == 1 and not panel[0].arguments and all(node.path in accepted for node in panel[0].children()):
            accepted[panel[0].path] = accepted[panel[0].path+'/@content'] = _PCB_PANEL_DEFAULTS

    if not asc and proofs.get(_PCB_LAST_DRC+'/@record') == _PCB_PREVIOUS_RULES:
        snapshot, current = added_nodes(root+'/LastDRC[1]'), after.select(root+'/DRC[1]')
        if len(snapshot) == len(current) == 1 and (
            _xml_contents(snapshot[0])[1:] == _xml_contents(current[0], omit_elements=_DRC_WINDOW_FIELDS)[1:]
        ):
            add_facts(snapshot[0], _PCB_PREVIOUS_RULES)

    grid = {path: values[path][1][2] for path, rule in proofs.items()
            if rule in (_PCB_STACK_GRID, _PCB_CACHED_POINT_GRID, _PCB_RULE_GRID,
                        PCB_PAD_ANGLE_GRID, PCB_PLACEMENT_ANGLE_GRID)}
    if grid and not asc:
        accepted.update(pcb_xml_serialized_grid(before, after, grid))
    for path in (root, root+'/Settings[1]', root+'/Settings[1]/Markings[1]'):
        left, right = before.select(path), after.select(path)
        if len(left) == len(right) == 1 and _order_with_insertions(left[0], right[0], accepted):
            accepted[path+'/@content'] = 'pcb-dip-reproduced-default-order'
    return accepted


def _order_with_insertions(before, after, approved):
    def content(node):
        return [item for item in node.items
                if not isinstance(item, SourceElement) or xml.syntax_role(item) not in ('attribute', 'comment', 'instruction')]

    def order(items):
        return tuple((isinstance(item, SourceElement), item.kind) for item in items)

    original, saved = content(before), content(after)
    original_paths = {item.path for item in original if isinstance(item, SourceElement)}
    remaining = [item for item in saved if not isinstance(item, SourceElement)
                 or item.path in original_paths or item.path not in approved]
    return len(saved) != len(remaining) and order(original) == order(remaining)


def _pcb_xml_patterns(document):
    """Match cache variants and placements to the patterns named by XML styles."""
    patterns = {_xml_key(node, 'PatternStyle'): node
                for node in document.select('/Source/Library/Library/Patterns/Pattern')}
    variants = {}
    for slot, component in enumerate(document.select('/Source/Library/Components/Component'), 1):
        for definition, part in enumerate(component.children('Part'), 1):
            attachment = part.child('Pattern')
            if attachment is None:
                continue
            style = _xml_key(attachment, 'Style')
            if style is not None and style in patterns:
                variants[slot, definition] = patterns[style]
    placements = {}
    for ordinal, component in enumerate(document.select('/Source/Board/Components/Component'), 1):
        style = _xml_key(component, 'PatternStyle')
        if style in patterns:
            placements[ordinal] = patterns[style], _xml_key(component, 'Side') == 'Bottom'
    return variants, placements


def _same_pcb_xml_placement_units(before, after):
    root = '/Source[1]'
    old, new = (tree.one(root) for tree in (before, after))
    profile, units = _xml_key(old, 'Version'), _xml_key(old, 'Units')
    if (profile, units) != (_xml_key(new, 'Version'), _xml_key(new, 'Units')):
        return None, None
    library = '/Source/Library/Library'
    for tree in (before, after):
        nested = tree.select(library)
        if len(nested) != 1 or (_xml_key(nested[0], 'Version'), _xml_key(nested[0], 'Units')) != (profile, units):
            return None, None
    return profile, units


def _pcb_xml_placed_pattern_pairs(before, after, *, match_rekeyed=False):
    def by_users(document):
        scope = '/Source/Library/Library/Patterns/Pattern'
        patterns = _xml_unique_keys(document, scope, 'PatternStyle')
        cached = {_xml_key(node, 'Style') for node in document.select('/Source/Library/Components/Component/Part/Pattern')}
        placed = defaultdict(list)
        for node in document.select('/Source/Board/Components/Component'):
            key = _xml_key(node, 'PatternStyle')
            if key and key in patterns and key not in cached:
                placed[key].append(node)

        groups = {}
        for key, rows in placed.items():
            users = tuple((row.path, _xml_key(row, 'Id'), _xml_key(row, 'UpdateId'), row.scalar('RefDes')) for row in rows)
            groups[(None if match_rekeyed else key, users)] = patterns[key], rows
        return groups

    earlier, saved = (by_users(tree) for tree in (before, after))
    for key in earlier.keys() & saved.keys():
        first, first_users = earlier[key]
        last, last_users = saved[key]
        if match_rekeyed or first.path == last.path:
            yield first, last, zip(first_users, last_users, strict=True)


def pcb_xml_reference_placed_template_defaults(before, after, left, right, input_delta, *, original):
    """Verify names and reference prefixes derived for paired inline templates."""
    if original is None or any(tree.metadata.get('source_version') not in _MEASURED_FOOTPRINT_XML_PROFILES
                               for tree in (before, after)):
        return {}, {}
    if not any(path.endswith(('/Pattern[1]/Name', '/Pattern[1]/RefDes', '/BaseName')) for path in left):
        return {}, {}
    placements = {row.path: row for row in original.select('/Board/Components/Component')}
    model, syntax = {}, {}
    for canonical, generated, owners in _pcb_xml_placed_pattern_pairs(before, after, match_rekeyed=True):
        same_declaration = (canonical.path == generated.path
                            and _xml_key(canonical, 'PatternStyle') == _xml_key(generated, 'PatternStyle'))
        rows = []
        for earlier, saved in owners:
            owner = earlier.path.removeprefix('/Source[1]')
            row = placements.get(owner)
            if (row is None or row.get('RefDes') != earlier.scalar('RefDes')
                    or not _pcb_owner_unchanged(left, right, input_delta, owner,
                                                ('@record', 'Name', 'RefDes', 'HiddenId', 'BottomSide'))
                    or not _pcb_owner_unchanged(left, right, input_delta, owner+'/Pattern[1]', ('@record', 'Type'))
                    or any(component.scalar('Name', '') != row.get('Name') for component in (earlier, saved))):
                break
            rows.append((row, row.child('Pattern')))
        else:
            prior_name, saved_name = (_xml_pad_label(pattern, 'Name') for pattern in (canonical, generated))
            if prior_name and saved_name and prior_name[1] and prior_name[1] != saved_name[1] and all(
                pattern.get('Name') == saved_name[1] and (saved_name[1] or row.get('Name')) == prior_name[1]
                for row, pattern in rows
            ):
                expected, retained = (('text', '', label[1]) for label in (prior_name, saved_name))
                paths = [pattern.path+'/Name' for _, pattern in rows]
                if all(left.get(path) == expected and right.get(path) == retained for path in paths):
                    model.update(dict.fromkeys(paths, _PCB_XML_TEMPLATE_NAME_RULE))
                    for row, _ in rows:
                        base = row.path+'/BaseName'
                        if row.get('BaseName') == '' and left.get(base) == expected and right.get(base) == retained:
                            model[base] = _PCB_XML_TEMPLATE_NAME_RULE
                    old_name, new_name = prior_name[0], saved_name[0]
                    if same_declaration and old_name is not None and new_name is not None:
                        syntax[old_name.path+'/@0'] = _PCB_XML_TEMPLATE_NAME_RULE
                        if len(old_name.arguments) != len(new_name.arguments):
                            syntax[old_name.path+'/@content'] = _PCB_XML_TEMPLATE_NAME_RULE

            prefix = _xml_attribute(canonical, 'RefDes')
            if (prefix is None or not prefix.values[0] or _xml_attribute(generated, 'RefDes') is not None
                    or not all(pattern.get('RefDes') in (None, '') and
                               _diptrace_native.split_refdes(row['RefDes'])[0] == prefix.values[0]
                               for row, pattern in rows)):
                continue
            paths = [pattern.path+'/RefDes' for _, pattern in rows]
            expected = ('text', '', prefix.values[0])
            if all(left.get(path) == expected and path not in right for path in paths):
                model.update(dict.fromkeys(paths, _PCB_XML_TEMPLATE_REFDES_RULE))
                if same_declaration:
                    syntax.update(dict.fromkeys((prefix.path, prefix.path+'/@0', prefix.path+'/@content'),
                                                _PCB_XML_TEMPLATE_REFDES_RULE))
    return model, syntax


def _pcb_xml_placement_extent_places(profile, units):
    if profile == '4.3.0.5':
        return {'mm': 4, 'mil': 4, 'inch': 6}.get(units)
    if profile == '5.3.5.1':
        return {'mm': 5, 'mil': 4}.get(units)
    return None


def _rounded_extent(value, places):
    return decimal_scale(value, places).to_integral_value(rounding=ROUND_HALF_EVEN)


def _within_extent_roundoff(earlier, later):
    low, high = sorted((float(earlier), float(later)))
    return 0 < low <= high < math.inf and high <= math.nextafter(low, math.inf, steps=2)


def _pcb_measured_placement_extent(owners, reopened, axis, shown, units):
    if reopened is None:
        return False
    for _, owner in owners:
        records = reopened.select(owner.path.removeprefix('/Source[1]')+'/Pattern')
        if len(records) != 1 or records[0].parent['RefDes'] != owner.scalar('RefDes'):
            return False
        pattern, = records
        bounds = pattern_bounds(pattern)
        if bounds is None or pattern[axis] != getattr(bounds, axis.lower()) or units.from_shared(pattern[axis]) != shown:
            return False
    return bool(owners)


def pcb_xml_equivalent_placement_extents(before, after, *, reopened=None):
    """Account for last-bit changes to a redundant placed footprint declaration."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    places = _pcb_xml_placement_extent_places(profile, display)
    if places is None:
        return {}
    units = LengthUnits(display)
    rules = {}
    for first, last, owners in _pcb_xml_placed_pattern_pairs(before, after):
        axes = ('Width', 'Height')
        placements = tuple(owners)
        changed = []
        for axis in axes:
            a, b = (_xml_attribute(row, axis) for row in (first, last))
            if a is None or b is None or a.values == b.values:
                continue
            old_value, new_value = (row.arguments[0] for row in (a, b))
            if any(value.kind != 'number' or value.unit for value in (old_value, new_value)):
                continue
            earlier, later = old_value.value, new_value.value
            if not _within_extent_roundoff(earlier, later):
                continue
            if (_rounded_extent(earlier, places) != _rounded_extent(later, places)
                    and not _pcb_measured_placement_extent(placements, reopened, axis, float(later), units)):
                continue
            if a.path == b.path:
                changed.append(a.path+'/@0')
        if changed and _xml_contents(first, omit=axes) == _xml_contents(last, omit=axes):
            rules.update(dict.fromkeys(changed, 'pcb-xml-redundant-placement-extent'))
    return rules


def _pcb_xml_pattern_pair(owner, patterns):
    if owner['placed'] is not None:
        old, new = (placements.get(int(owner['placed']), (None, False)) for _, placements in patterns)
    else:
        key = int(owner['slot']), int(owner['definition'])
        old, new = ((variants.get(key), False) for variants, _ in patterns)
    a, reflected_before = old
    b, reflected_after = new
    if a is None or b is None or reflected_before != reflected_after:
        return None
    return a, b, reflected_after


def _pcb_xml_pad_pair(pad, patterns):
    pair = _pcb_xml_pattern_pair(pad, patterns)
    if pair is None:
        return None
    a, b, reflected = pair
    scope = f"Pads[1]/Pad[{pad['pad']}]"
    previous, actual = a.select(scope), b.select(scope)
    if len(previous) != 1 or len(actual) != 1:
        return None
    return previous[0], actual[0], reflected


def _pcb_xml_pad_angle(pad, patterns, saved):
    pair = _pcb_xml_pad_pair(pad, patterns)
    if pair is None:
        return None
    first, last, reflected = pair
    if first.path != last.path:
        return None
    if any(_xml_key(first, name) != _xml_key(last, name) for name in ('Id', 'Group', 'Side', 'Style')):
        return None
    if _xml_contents(first, omit=('Angle',)) != _xml_contents(last, omit=('Angle',)):
        return None
    old_angle, new_angle = (_xml_attribute(row, 'Angle') for row in (first, last))
    if reflected:
        saved = _reflected_angle(saved)
    if old_angle is not None and new_angle is not None and _number_equals(new_angle.values[0], saved):
        return new_angle.path+'/@0'
    return None


def _pcb_xml_cached_pad_pins(document, slot):
    by_id = {}
    parts = document.select(f'/Source/Library/Components/Component[{slot}]/Part')
    primary_name = tuple(row.values for row in parts[0].children('Name')) if parts else ()
    for part_index, part in enumerate(parts):
        unit = tuple(row.values for row in part.children('PartName'))
        owner = (primary_name, unit, _xml_key(part, 'PartType'))
        for pin_index, pin in enumerate(part.select('Pins/Pin')):
            key = _xml_key(pin, 'PadId')
            names = pin.children('Name')
            if (type(key) is int and key > 0 and len(names) == 1 and not names[0].children()
                    and len(names[0].arguments) == 1 and names[0].values[0]):
                by_id.setdefault(key, []).append((part_index, pin_index, owner, names[0].values[0]))
    return by_id


def _xml_pad_label(pad, tag):
    rows = pad.children(tag)
    if not rows:
        return None, ''
    if len(rows) != 1:
        return None
    row = rows[0]
    if (row.children() or xml.syntax_role(row) == 'attribute' or len(row.arguments) > 1
            or (row.values and not isinstance(row.values[0], str))):
        return None
    return row, row.values[0] if row.values else ''


def _pcb_xml_serialized_labels(first, last, label_rows, rule, *, align_footprints=False):
    if ((first.path != last.path and not align_footprints)
            or any(_xml_key(first, name) != _xml_key(last, name) for name in ('Id', 'Group', 'Side'))):
        return {}
    accepted, added, removed = {}, set(), set()

    def approve(suffix):
        old, new = first.path+suffix, last.path+suffix
        accepted[old if old == new else (old, new)] = rule

    for old, new in label_rows:
        path = (old if old is not None else new).path
        suffix = path.removeprefix(first.path if old is not None else last.path)
        approve(suffix+'/@0')
        if old is None or new is None:
            approve(suffix)
            approve(suffix+'/@content')
            (added if old is None else removed).add(path)
        elif len(old.arguments) != len(new.arguments):
            approve(suffix+'/@content')
    if ((removed and not added and _order_with_insertions(last, first, removed))
            or (added and not removed and _order_with_insertions(first, last, added))):
        approve('/@content')
    return accepted


def _pcb_xml_cached_pad_notes(before, after, left, right, input_delta):
    """Verify legacy cache pad notes derived from the owning symbol's pins."""
    if any(tree.metadata.get('source_version') != '4.3.0.5' for tree in (before, after)):
        return {}, {}
    source, output = input_delta
    text = ('text', '')
    modeled, serialized, pins = {}, {}, {}
    patterns = None
    for path in left.keys() & right.keys():
        canonical, generated = left[path], right[path]
        if (canonical == generated or canonical[:2] != text or generated[:2] != text or not canonical[2]
                or (pad := _PCB_PAD_NAME.fullmatch(path)) is None or pad['definition'] != '1'):
            continue
        authored = source.get(path, None if path in output else generated)
        if (authored != generated or not _same_pcb_pad(path, left, right, ignore=('Name',))
                or not _same_pcb_pad(path, source, output)):
            continue
        if patterns is None:
            patterns = _pcb_xml_patterns(before), _pcb_xml_patterns(after)
        pair = _pcb_xml_pad_pair(pad, patterns)
        if pair is None:
            continue
        first, last, _ = pair
        if tuple(n.values for n in first.children('Number')) != tuple(n.values for n in last.children('Number')):
            continue
        old, new = (_xml_pad_label(row, 'Note') for row in (first, last))
        if old is None or new is None or (old[1], new[1]) != (canonical[2], generated[2]):
            continue
        slot = pad['slot']
        if slot not in pins:
            pins[slot] = _pcb_xml_cached_pad_pins(before, slot), _pcb_xml_cached_pad_pins(after, slot)
        pad_ids = tuple(_xml_key(row, 'Id') for row in (first, last))
        if pad_ids[0] != pad_ids[1] and any(
                type(key) is not int or key <= 0
                or sum(_xml_key(member, 'Id') == key for member in row.parent.children('Pad')) != 1
                for row, key in zip((first, last), pad_ids, strict=True)):
            continue
        a, b = (rows.get(key) for rows, key in zip(pins[slot], pad_ids, strict=True))
        if not a or a != b or a[-1][-1] != canonical[2]:
            continue
        modeled[path] = _PCB_XML_CACHED_PAD_NOTE
        serialized.update(_pcb_xml_serialized_labels(first, last, [(old[0], new[0])], _PCB_XML_CACHED_PAD_NOTE,
                                                      align_footprints=True))
    return modeled, serialized


def _pcb_xml_pin_signature(pin):
    name = _xml_pad_label(pin, 'Name')
    key = _xml_key(pin, 'PadId')
    if name is None or type(key) is not int:
        return None
    return name[1], *(_xml_key(pin, field) for field in ('Type', 'Orientation', 'ElectricType')), key


def _pcb_retained_cached_pin_labels(original, actual, part):
    if not hasattr(original, 'select') or not hasattr(actual, 'select'):
        return ()
    old, new = (doc.select(part) for doc in (original, actual))
    if len(old) != 1 or len(new) != 1:
        return ()
    first, last = old[0], new[0]
    if any(first.get(field) != last.get(field) for field in ('Name', 'PartName', 'RefDes', 'PartType', 'Type')):
        return ()

    def pin_rows(pins):
        rows = []
        for pin in pins:
            pad = pin.get('Pad')
            identity = tuple(pin.get(field) for field in ('Name', 'Number', 'Type', 'Orientation', 'StringNumber'))
            target = None
            if pad is None:
                target = ('unassigned',)
            elif hasattr(pad, 'path'):
                target = ('pad', pad.path)
            rows.append((identity, target))
        return rows

    original_pins = [pin for pin in first.select('Pins/Pin') if pin.get('Enabled')]
    saved_pins = last.select('Pins/Pin')
    if any(not pin.get('Enabled') for pin in saved_pins):
        return ()
    old_rows, saved_rows = pin_rows(original_pins), pin_rows(saved_pins)
    if [row[0] for row in old_rows] != [row[0] for row in saved_rows]:
        return ()
    return tuple(identity[-1] if target is not None and target == previous else None
                 for (_, previous), (identity, target) in zip(old_rows, saved_rows, strict=True))


def _pcb_unique_pin_position(rows, keys, selected, signature):
    def position(row):
        return tuple(_xml_key(row, axis) for axis in ('X', 'Y', 'Length'))

    anchor = position(selected)
    return sum(key == signature and position(row) == anchor for row, key in zip(rows, keys, strict=True)) == 1


def pcb_xml_reference_cached_pin_labels(before, after, left, right, input_delta, *, original=None, actual=None):
    """Identify a legacy editor omission while proving the authored label survives."""
    profile = before.metadata.get('source_version')
    if profile not in ('4.3.0.5', '4.9.5.0') or profile != after.metadata.get('source_version'):
        return {}, {}
    source, output = input_delta
    candidates = defaultdict(list)
    for path in left.keys() & right.keys():
        a, b = left[path], right[path]
        if a != _EMPTY_TEXT or b[:2] != _EMPTY_TEXT[:2] or not b[2]:
            continue
        if (match := _PCB_CACHE_PIN_LABEL.fullmatch(path)) is None:
            continue
        candidates[int(match['slot']), int(match['definition'])].append((int(match['pin']), path, b[2]))
    if not candidates:
        return {}, {}

    scope = '/Source/Library/Components/Component'
    old, new = (tree.select(scope) for tree in (before, after))
    if len(old) != len(new):
        return {}, {}
    modeled, serialized = {}, {}
    rule = _PCB_XML_REFERENCE_PIN_LABEL_OMISSION
    for (slot, unit), values in candidates.items():
        if slot > len(old):
            continue
        definitions, saved_definitions = (components[slot - 1].children('Part') for components in (old, new))
        if len(definitions) != len(saved_definitions) or unit > len(definitions):
            continue
        primary, written_primary = definitions[0], saved_definitions[0]
        if not primary.scalar('Name') or any(primary.scalar(k) != written_primary.scalar(k) for k in ('Name', 'RefDes')):
            continue
        first, last = definitions[unit - 1], saved_definitions[unit - 1]
        if first.scalar('PartName') != last.scalar('PartName') or _xml_key(first, 'PartType') != _xml_key(last, 'PartType'):
            continue
        pin_rows, written_rows = (part.select('Pins/Pin') for part in (first, last))
        signatures, written_signatures = ([_pcb_xml_pin_signature(pin) for pin in pins] for pins in (pin_rows, written_rows))
        if None in signatures or None in written_signatures:
            continue
        if [key[:-1] for key in signatures] != [key[:-1] for key in written_signatures]:
            continue
        old_count, new_count = Counter(signatures), Counter(written_signatures)
        authored_labels = None
        for pin, path, label in values:
            index = pin - 1
            if index >= len(pin_rows):
                continue
            owner = path.removesuffix('/StringNumber')
            identity = tuple(owner+'/'+field for field in ('@record', 'Enabled', 'Name', 'Type', 'Orientation', 'Number', 'Pad'))
            if any(left.get(p) != right.get(p) for p in identity):
                continue
            a, b = pin_rows[index], written_rows[index]
            if old_count[signatures[index]] != 1 or new_count[written_signatures[index]] != 1:
                coordinates = tuple(owner+'/'+field for field in ('X', 'Y', 'Length'))
                if any(left.get(p) != right.get(p) for p in coordinates):
                    continue
                # Coincident duplicates remain ambiguous. A distinct saved
                # pin position can identify the intended member on both sides.
                if (not _pcb_unique_pin_position(pin_rows, signatures, a, signatures[index])
                        or not _pcb_unique_pin_position(written_rows, written_signatures, b, written_signatures[index])):
                    continue
            if signatures[index][-1] != written_signatures[index][-1]:
                # The two saved keys may identify the same live pad. Keep the
                # key difference itself in the ordinary syntax comparison.
                matches = actual.select(owner) if hasattr(actual, 'select') else ()
                if len(matches) != 1 or not hasattr(matches[0].get('Pad'), 'path'):
                    continue
            retained_at_position = (source.get(path, None if path in output else right[path]) == right[path]
                                    and all(source.get(p) == output.get(p) for p in identity))
            if not retained_at_position:
                if authored_labels is None:
                    authored_labels = _pcb_retained_cached_pin_labels(original, actual, owner.split('/Pins[1]/')[0])
                if index >= len(authored_labels) or authored_labels[index] != label:
                    continue
            previous, retained = (_xml_pad_label(row, 'PadNumber') for row in (a, b))
            if previous != (None, '') or retained is None or retained[1] != label:
                continue
            modeled[path] = rule
            serialized.update(_pcb_xml_serialized_labels(a, b, [(None, retained[0])], rule))
    return modeled, serialized


def _pcb_xml_placement_rows(document):
    placements, labels, first = {}, Counter(), {}
    for i, row in enumerate(document.select('/Source/Board/Components/Component'), 1):
        names = row.children('RefDes')
        label = ''
        if len(names) == 1 and not names[0].children() and len(names[0].arguments) == 1:
            value = names[0].values[0]
            if isinstance(value, str):
                label = value
        placements[i] = row, label
        folded = label.casefold()
        labels[folded] += 1
        labels[folded, _xml_key(row, 'UpdateId')] += 1
        first.setdefault(_xml_key(row, 'PatternStyle'), i)
    return placements, labels, first


def _pcb_xml_standalone_pad_labels(before, after, left, right, input_delta):
    """Verify legacy label reuse from the first placement using a shared style."""
    if any(tree.metadata.get('source_version') != '4.3.0.5' for tree in (before, after)):
        return {}, {}
    candidates = {}
    for path in left.keys() & right.keys():
        if left[path] != right[path] and (pad := _PCB_PAD_LABEL.fullmatch(path)):
            if pad['placed'] is not None and pad['pad'] == '1':
                candidates[int(pad['placed'])] = path.rsplit('/', 1)[0]
    if not candidates:
        return {}, {}

    source, output = input_delta
    text = ('text', '')
    old, old_refs, first_use = _pcb_xml_placement_rows(before)
    new, new_refs, _ = _pcb_xml_placement_rows(after)
    _, old_patterns = _pcb_xml_patterns(before)
    _, new_patterns = _pcb_xml_patterns(after)
    modeled, serialized = {}, {}

    def matching_placement(index):
        a, label = old.get(index, (None, ''))
        b, generated_label = new.get(index, (None, ''))
        if a is None or b is None or _xml_key(a, 'Type') != 'Pad' or _xml_key(b, 'Type') not in ('Pad', '14', 14):
            return None
        if not label or label != generated_label:
            return None
        folded = label.casefold()
        if old_refs[folded] == new_refs[folded] == 1:
            return a
        key = _xml_key(a, 'UpdateId')
        if (type(key) is int and key >= 0 and key == _xml_key(b, 'UpdateId')
                and old_refs[folded, key] == new_refs[folded, key] == 1):
            return a
        return None

    for index, owner in candidates.items():
        if (placement := matching_placement(index)) is None:
            continue
        style_key = _xml_key(placement, 'PatternStyle')
        donor = first_use.get(style_key)
        if not style_key or donor is None or index == donor or matching_placement(donor) is None:
            continue
        if (old_pattern := old_patterns.get(index)) is None or (new_pattern := new_patterns.get(index)) is None:
            continue
        if (donor_pattern := new_patterns.get(donor)) is None or old_pattern[1] != new_pattern[1]:
            continue
        first, last, original = [pattern.select('Pads[1]/Pad') for pattern, _ in (old_pattern, new_pattern, donor_pattern)]
        if len(first) != 1 or len(last) != 1 or len(original) != 1:
            continue
        a, b, d = first[0], last[0], original[0]
        if (_xml_contents(b, omit_elements=('Number', 'Note')) !=
                _xml_contents(d, omit_elements=('Number', 'Note'))):
            continue
        if (not _same_pcb_pad(owner+'/Name', left, right, ignore=_PCB_PAD_LABEL_FIELDS)
                or not _same_pcb_pad(owner+'/Name', source, output)):
            continue
        donor_owner = f'{_PCB_BOARD}/Components[1]/Component[{donor}]/Pattern[1]/Pads[1]/Pad[1]'
        changes, raw_changes = {}, []
        for field, tag in _PCB_PAD_LABEL_FIELDS.items():
            path, donor_path = owner+'/'+field, donor_owner+'/'+field
            canonical, generated, retained = (_xml_pad_label(row, tag) for row in (a, b, d))
            if canonical is None or generated is None or retained is None or canonical[1] != retained[1]:
                break
            expected, actual = (*text, canonical[1]), (*text, generated[1])
            # Sparse deltas omit equal facts. Verify changes and retained authored
            # values wherever either comparison recorded them.
            if (left.get(path, None if path in right else expected) != expected
                    or right.get(path, None if path in left else actual) != actual
                    or source.get(path, None if path in output else actual) != actual
                    or source.get(donor_path, None if donor_path in output else expected) != expected
                    or left.get(donor_path, None if donor_path in right else expected) != expected
                    or right.get(donor_path, None if donor_path in left else expected) != expected):
                break
            if expected != actual:
                changes[path] = _PCB_XML_STANDALONE_PAD_LABEL
                raw_changes.append((canonical[0], generated[0]))
        else:
            modeled.update(changes)
            serialized.update(_pcb_xml_serialized_labels(a, b, raw_changes, _PCB_XML_STANDALONE_PAD_LABEL))
    return modeled, serialized


def pcb_xml_pad_angle_precision(before, after, left, right, input_delta, *, verified_labels=()):
    """Compare the canonical printed angle with the full angle retained from input."""
    version = before.metadata.get('source_version')
    unit = before.metadata.get('units')
    places = _PCB_XML_ANGLE_DECIMALS.get(version, {}).get(unit)
    if places is None or (version, unit) != (after.metadata.get('source_version'), after.metadata.get('units')):
        return {}, {}
    source, output = input_delta
    radians = ('number', 'radians')
    modeled, serialized = {}, {}
    patterns = None
    for path in left.keys() & right.keys():
        canonical, generated = left[path], right[path]
        if (canonical == generated or canonical[:2] != radians or generated[:2] != radians
                or (pad := _PCB_PAD_ANGLE.fullmatch(path)) is None):
            continue
        authored = source.get(path, None if path in output else generated)
        owner = path.rsplit('/', 1)[0]
        labels = tuple(name for name in _PCB_PAD_LABEL_FIELDS if owner+'/'+name in verified_labels)
        if (authored is None or authored[:2] != radians
                or not _same_pcb_pad(path, left, right, ignore=labels)
                or not _same_pcb_pad(path, source, output)):
            continue
        if patterns is None:
            patterns = _pcb_xml_patterns(before), _pcb_xml_patterns(after)
        pair = _pcb_xml_pad_pair(pad, patterns)
        if pair is None:
            continue
        first, last, reflected = pair
        if ('StringNumber' not in labels and tuple(child.values for child in first.children('Number'))
                != tuple(child.values for child in last.children('Number'))):
            continue
        libraries = (row.parent.parent.parent.parent for row in (first, last))
        if any(library.scalar('Units', unit) != unit for library in libraries):
            continue
        old, new = (_xml_attribute(row, 'Angle') for row in (first, last))
        if old is None or new is None:
            continue
        native = _reflected_angle(authored[2]) if reflected else authored[2]
        printed = decimal_scale(decimal_scale(native, places).to_integral_value(rounding=ROUND_HALF_EVEN), -places)
        if not _number_equals(old.values[0], printed) or not _number_equals(new.values[0], native):
            continue
        expected = (_reflected_angle(float(printed)), _reflected_angle(native)) if reflected else (float(printed), native)
        if (canonical[2], generated[2]) != expected:
            continue
        modeled[path] = _PCB_XML_PAD_ANGLE_PRECISION
        # A renamed pad style stays visible in the syntax comparison. Its key
        # does not affect the angle of this already matched physical pad.
        if old.path == new.path and all(_xml_key(first, name) == _xml_key(last, name)
                                       for name in ('Id', 'Group', 'Side')):
            serialized[new.path+'/@0'] = _PCB_XML_PAD_ANGLE_PRECISION
    return modeled, serialized


def pcb_xml_reference_pad_fields(before, after, left, right, input_delta, *, native_input, verified_templates):
    model, serialized = _pcb_xml_cached_pad_notes(before, after, left, right, input_delta)
    labels, serialized_labels = _pcb_xml_standalone_pad_labels(before, after, left, right, input_delta)
    model.update(labels)
    serialized.update(serialized_labels)
    angles, serialized_angles = pcb_xml_pad_angle_precision(before, after, left, right, input_delta,
                                                            verified_labels=model)
    model.update(angles)
    serialized.update(serialized_angles)
    dimensions, raw_dimensions = _pcb_xml_pad_dimensions(
        before, after, left, right, input_delta, native_input=native_input,
        verified_labels=model, verified_templates=verified_templates)
    model.update(dimensions)
    serialized.update(raw_dimensions)
    return model, serialized


_PCB_XML_OBROUND_CONTOUR = 'pcb-xml-reference-obround-compatibility-contour'
_PCB_OBROUND_CONTOUR = re.compile(
    rf'{_PCB_XML_PATTERN_OWNER}(?:{_PAD_ORDINAL}/PadPoints_New|/PadPoints)\[1\]/pt\[1\]/@record')


def _pcb_obround_style(selector, styles, dimensions, units):
    style = styles.get(_xml_key(selector, 'Style')) if selector is not None else None
    stack = style.child('MainStack') if style is not None else None
    if stack is None or _xml_key(stack, 'Shape') != 'Obround':
        return None
    if any(not _number_equals(_xml_key(stack, axis), units.from_shared(size))
           for axis, size in zip(('Width', 'Height'), dimensions, strict=True)):
        return None
    return stack if all(_xml_key(stack, axis) in (None, 0) for axis in ('XOff', 'YOff')) else None


def pcb_xml_reference_obround_contours(before, after, left, right, input_delta, *, original):
    """Verify stored compatibility contours omitted for standalone obround pads."""
    profile, unit = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or unit is None or not hasattr(original, 'select'):
        return {}, {}
    candidates = [(int(match['placed']), match['pad'] is not None, path.split('/PadPoints', 1)[0])
                  for path in right.keys() - left.keys() if (match := _PCB_OBROUND_CONTOUR.fullmatch(path))
                  and match['placed'] is not None and match['pad'] in (None, '1')]
    if not candidates:
        return {}, {}
    units = LengthUnits(unit)
    a, names_a, _ = _pcb_xml_placement_rows(before)
    b, names_b, _ = _pcb_xml_placement_rows(after)
    old, new = (_pcb_xml_patterns(document)[1] for document in (before, after))
    earlier, saved = (_xml_pad_styles(document, '/Source/Library/Library') for document in (before, after))
    model, syntax = {}, {}
    for index, is_pad, owner in candidates:
        first, label = a.get(index, (None, ''))
        last, current = b.get(index, (None, ''))
        if (not label or label != current or names_a[label.casefold()] != 1 or names_b[label.casefold()] != 1
                or _xml_key(first, 'Type') != 'Pad' or _xml_key(last, 'Type') not in ('Pad', 14, '14')
                or _xml_key(first, 'Id') != _xml_key(last, 'Id')
                or any(_xml_key(row, 'Side') != 'Top' for row in (first, last))
                or index not in old or index not in new):
            continue
        selectors = []
        for footprint, _ in (old[index], new[index]):
            pads = _xml_records(footprint, 'Pads', 'Pad')
            if len(pads) != 1:
                break
            selectors.append(pads[0] if is_pad else footprint.child('DefPad'))
        if len(selectors) != 2 or any(row is None for row in selectors):
            continue
        if is_pad and (not _same_pcb_pad(owner+'/X', left, right) or not _same_pcb_pad(owner+'/X', *input_delta)
                       or any(_xml_key(selectors[0], field) != _xml_key(selectors[1], field)
                              for field in ('Id', 'X', 'Y', 'Angle'))):
            continue
        source = original.select(owner)
        if len(source) != 1:
            continue
        row = source[0]
        suffix, contour = ('_New', 'PadPoints_New') if is_pad else ('', 'PadPoints')
        dimensions = tuple(row.get('Pad'+axis+suffix) for axis in ('Width', 'Height'))
        if (any(size is None or not 0 < size <= _BINARY_COORDINATE_LIMIT for size in dimensions)
                or row.get('PadShape'+suffix) != 1 or any(row.get(axis) for axis in ('PadShape_X', 'PadShape_Y'))):
            continue
        # Measure the retained octagon against the minor span. The two
        # obround dimensions determine the active copper.
        minor = min(dimensions)
        vertices = [(_wire_grid(minor*math.cos(i*math.pi/4-math.pi/8)),
                     _wire_grid(minor*math.sin(i*math.pi/4-math.pi/8))) for i in range(8)]
        points = row.select(contour+'/pt')
        if vertices != [(point['X'], point['Y']) for point in points] or any(point.incoming() for point in points):
            continue
        reference, generated = (_pcb_obround_style(pad, styles, dimensions, units)
                                for pad, styles in zip(selectors, (earlier, saved), strict=True))
        if (reference is None or generated is None or _xml_contour_vertices(reference) != ()
                or _xml_key(reference.parent, 'Type') != _xml_key(generated.parent, 'Type')):
            continue
        wire = _xml_contour_vertices(generated)
        if wire is None or len(wire) != len(vertices) or not all(
                _number_equals(x.values[0], units.from_shared(a)) and _number_equals(y.values[0], -units.from_shared(b))
                for (x, y), (a, b) in zip(wire, vertices, strict=True)):
            continue
        table = owner+f'/{contour}[1]'
        facts, _ = _xml_contour_facts(table, wire, units, 1)
        added = facts.keys() & right.keys()
        if (facts.keys() - {table+'/@record'} - added or added & left.keys()
                or any(right[path] != facts[path] for path in added)):
            continue
        model.update(dict.fromkeys(added, _PCB_XML_OBROUND_CONTOUR))
        if reference.path == generated.path and reference.child('Points') is None:
            accepted = _xml_subtree_rules(generated.one('Points'), _PCB_XML_OBROUND_CONTOUR)
            if _order_with_insertions(reference, generated, accepted):
                accepted[generated.path+'/@content'] = _PCB_XML_OBROUND_CONTOUR
            syntax.update(accepted)
    return model, syntax


_PCB_XML_POLYGON_PRECISION = 'pcb-xml-reference-polygon-print'
_PCB_XML_POLYGON_START = 'pcb-xml-reference-polygon-start'
_PCB_POLYGON_COORDINATE = re.compile(
    rf'{_PCB_XML_PATTERN_OWNER}(?:{_PAD_ORDINAL}/PadPoints_New|/PadPoints)\[1\]/pt\[\d+\]/[XY]')
_PCB_POLYGON_PLACES = {'4.3.0.5': {'mm': 4, 'mil': 4, 'inch': 6}, '5.3.5.1': {'mil': 4}}


def _pcb_polygon_style_uses(pattern_pair, match, *, verified_name):
    old, new, reflected = pattern_pair
    if not verified_name and old.scalar('Name') != new.scalar('Name'):
        return None
    if match['pad'] is None:
        return old.child('DefPad'), new.child('DefPad'), 1
    a, b = (_xml_records(row, 'Pads', 'Pad') for row in (old, new))
    index = int(match['pad']) - 1
    if len(a) != len(b) or not 0 <= index < len(a):
        return None
    first, last = a[index], b[index]
    if (first.scalar('Number') != last.scalar('Number')
            or any(_xml_key(first, key) != _xml_key(last, key) for key in ('Id', 'Group', 'Side'))):
        return None
    return first, last, -1 if reflected else 1


def pcb_xml_unreferenced_pad_polygons(left, right, original, reference, generated):
    documents = original, reference, generated
    if any(not hasattr(doc, 'select') for doc in documents):
        return set()
    candidates = {path.split('/PadPoints_New', 1)[0]: match for path in left.keys() & right.keys()
                  if '/PadPoints_New[1]/' in path and left[path] != right[path]
                  and (match := _PCB_POLYGON_COORDINATE.fullmatch(path)) is not None}
    safe = set()
    for owner, match in candidates.items():
        scope = owner.split('/Pattern[1]/', 1)[0]
        fields = ('RefDes',) if match['placed'] is not None else ('Name', 'PartName', 'PartType')
        if match['placed'] is None:
            scope += '/Part[1]'
        identities = []
        for doc in documents:
            points = doc.select(owner+'/PadPoints_New[1]/pt')
            records = doc.select(scope)
            if len(records) != 1 or not points or any(point.incoming() for point in points):
                break
            identities.append(tuple(records[0].get(field) for field in fields))
        else:
            if all(identity == identities[0] for identity in identities[1:]):
                safe.add(owner)
    return safe


def _pcb_polygon_print_matches(reference, generated, places):
    return all(old.values == new.values or _xml_measured_rounding(old, new, places, include_zero=True)
               for old, new in zip(reference, generated, strict=True))


def _pcb_polygon_shifted_start(reference, generated, places):
    # Keep every vertex and the same winding, including repeated traversals.
    # The caller has verified that none of the vertices is a reference target.
    size = len(reference)
    if size < 3:
        return False
    return any(_pcb_polygon_print_matches(reference[0], generated[i], places)
               and all(_pcb_polygon_print_matches(reference[j], generated[(i+j) % size], places)
                       for j in range(1, size))
               for i in range(1, size))


def _pcb_printed_polygon_extents(stacks, contours, source, points, units, places, left, right, point_table):
    """Account for a width or height that measures the already verified contour."""
    for axis, field in enumerate(('Width', 'Height')):
        attributes = [_xml_attribute(stack, field) for stack in stacks]
        if any(value is None or value.arguments[0].kind != 'number' or value.arguments[0].unit
               for value in attributes):
            continue
        name = f'Pad{field}' + ('_New' if point_table == 'PadPoints_New' else '')
        authored = [point['XY'[axis]] for point in points]
        extent = max(authored) - min(authored)
        stored = source.get(name)
        if (extent <= 0 or stored is None or stored <= 0
                or not _number_equals(attributes[1].values[0], units.from_shared(stored))
                or (stored != extent and not _xml_measured_rounding(*attributes, places))):
            continue
        spans = []
        for vertices in contours:
            lengths = [units.to_shared(vertex[axis].values[0]) for vertex in vertices]
            spans.append(max(lengths) - min(lengths))
        path = source.path+'/'+name
        decoded = tuple(units.to_shared(value.values[0]) for value in attributes)
        if (decoded[0] == spans[0] > 0 and (stored != extent or decoded[1] == spans[1])
                and all(facts.get(path) == ('number', 'shared length', value)
                        for facts, value in zip((left, right), decoded, strict=True))):
            yield path, 'pcb-xml-reference-polygon-extent'


def _pcb_printed_polygon(stacks, row, contour, units, places, x_sign, left, right, *, allow_shifted_start):
    first, last = (_xml_contour_vertices(stack) for stack in stacks)
    points = row.select(contour+'/pt')
    if not first or last is None or not len(first) == len(last) == len(points):
        return {}, {}
    rule = _PCB_XML_POLYGON_PRECISION
    if not all(_pcb_polygon_print_matches(a, b, places) for a, b in zip(first, last, strict=True)):
        if not allow_shifted_start or not _pcb_polygon_shifted_start(first, last, places):
            return {}, {}
        rule = _PCB_XML_POLYGON_START
    model, syntax = {}, {}
    for reference_point, generated_point, point in zip(first, last, points, strict=True):
        for axis, old, new, sign in zip(('X', 'Y'), reference_point, generated_point, (x_sign, -1), strict=True):
            if not _number_equals(new.values[0], sign*units.from_shared(point[axis])):
                return {}, {}
            path = point.path+'/'+axis
            previous, generated = (('number', 'shared length', sign*units.to_shared(raw.values[0])) for raw in (old, new))
            if previous != generated:
                if left.get(path) != previous or right.get(path) != generated:
                    return {}, {}
                model[path] = rule
            # The serialized style comparison verifies the use roster before
            # applying proofs between different declaration addresses.
            if rule == _PCB_XML_POLYGON_PRECISION and old.values != new.values:
                syntax[_xml_wire_pair(old.path+'/@0', new.path+'/@0')] = rule
    if model and rule == _PCB_XML_POLYGON_PRECISION:
        model.update(_pcb_printed_polygon_extents(stacks, (first, last), row, points, units, places, left, right, contour))
    return model, syntax


def pcb_xml_polygon_placement_measurements(original, reference, generated, left, right):
    """Measure changed footprint extents on the same standalone polygon pad."""
    if not hasattr(original, 'select'):
        return {}
    candidates = {match['owner']+'/Pattern[1]' for path in left.keys() & right.keys()
                  if path.endswith(('/Width', '/Height')) and left[path] != right[path]
                  and (match := _PCB_PLACED_EXTENT.fullmatch(path))}
    result = {}
    for path in candidates:
        rows = [document.select(path) for document in (original, reference, generated)]
        if any(len(found) != 1 for found in rows):
            continue
        footprints = [found[0] for found in rows]
        pads = [footprint.select('Pads/Pad') for footprint in footprints]
        if (any(footprint['Type'] != 14 or len(members) != 1 or members[0]['PadShape_New'] != 3
                for footprint, members in zip(footprints, pads, strict=True))
                or any(footprint.select('Holes/Hole') or footprint.select('Shapes/Shape') for footprint in footprints[1:])):
            continue
        positions = [tuple(pad[0][field] for field in ('X', 'Y', 'PadAngle', 'PadShape_X', 'PadShape_Y'))
                     for pad in pads]
        if not positions[0] == positions[1] == positions[2]:
            continue
        try:
            bounds = [pattern_bounds(footprint) for footprint in footprints]
        except (ValueError, LookupError):
            continue
        if any(bound is None for bound in bounds):
            continue
        for field in ('Width', 'Height'):
            sizes = tuple(getattr(bound, field.lower()) for bound in bounds)
            if (sizes[0] == sizes[2] and sizes[0] != sizes[1]
                    and sizes == tuple(footprint[field] for footprint in footprints)):
                result.setdefault(path, {})[field] = sizes[1:]
    return result


def _pcb_printed_polygon_placement_extents(patterns, owner, sizes, units, places, left, right):
    """Verify selected template lengths before accepting the measured envelope."""
    for field, measured in sizes.items():
        old, new = (_xml_attribute(row, field) for row in patterns)
        if (old is None or new is None or not _number_equals(new.values[0], units.from_shared(measured[1]))
                or not (old.values == new.values or _xml_measured_rounding(old, new, places))):
            continue
        path = owner+'/'+field
        if all(facts.get(path) == ('number', 'shared length', value)
               for facts, value in zip((left, right), measured, strict=True)):
            yield path, 'pcb-xml-reference-polygon-placement-extent'


def pcb_xml_reference_polygon_contours(before, after, left, right, input_delta, *, original, verified_templates,
                                       unreferenced=(), placement_measurements=None):
    """Verify every active polygon vertex against the original native pad."""
    profile, unit = _same_pcb_xml_placement_units(before, after)
    places = _PCB_POLYGON_PLACES.get(profile, {}).get(unit)
    if places is None or not hasattr(original, 'select'):
        return {}, {}
    candidates = {path.split('/PadPoints', 1)[0]: match for path in left.keys() & right.keys()
                  if '/PadPoints' in path and (match := _PCB_POLYGON_COORDINATE.fullmatch(path)) is not None
                  and left[path] != right[path]}
    if not candidates:
        return {}, {}
    patterns = tuple(_pcb_xml_patterns(document) for document in (before, after))
    styles = tuple(_xml_pad_styles(document, '/Source/Library/Library') for document in (before, after))
    units = LengthUnits(unit)
    model, syntax = {}, {}
    for owner, match in candidates.items():
        is_pad = match['pad'] is not None
        if is_pad and (not _same_pcb_pad(owner+'/X', left, right) or not _same_pcb_pad(owner+'/X', *input_delta)):
            continue
        source = original.select(owner)
        if len(source) != 1 or source[0].get('PadShape_New' if is_pad else 'PadShape') != 3:
            continue
        template = owner.partition('/Pads[1]/')[0]+'/Name'
        verified_name = verified_templates.get(template) == _PCB_XML_TEMPLATE_NAME_RULE
        matched = _pcb_xml_pattern_pair(match, patterns)
        if matched is None or (pair := _pcb_polygon_style_uses(matched, match, verified_name=verified_name)) is None:
            continue
        old, new, sign = pair
        if old is None or new is None:
            continue
        use = [catalog.get(_xml_key(pad, 'Style')) for catalog, pad in zip(styles, (old, new), strict=True)]
        if any(style is None for style in use) or _xml_key(use[0], 'Type') != _xml_key(use[1], 'Type'):
            continue
        stacks = [style.child('MainStack') for style in use]
        if any(stack is None or _xml_key(stack, 'Shape') != 'Polygon' for stack in stacks):
            continue
        contour = 'PadPoints_New' if is_pad else 'PadPoints'
        decoded, printed = _pcb_printed_polygon(stacks, source[0], contour, units, places, sign, left, right,
                                                allow_shifted_start=profile == '4.3.0.5' and owner in unreferenced)
        model.update(decoded)
        syntax.update(printed)
        if is_pad and placement_measurements and _PCB_XML_POLYGON_PRECISION in decoded.values():
            path = owner.partition('/Pads[1]/')[0]
            if sizes := placement_measurements.get(path):
                model.update(_pcb_printed_polygon_placement_extents(matched[:2], path, sizes, units, places, left, right))
    return model, syntax


def _pcb_xml_placement_angle(before, after, angle, saved):
    old, new = (tree.select('/Source[1]'+angle['owner']) for tree in (before, after))
    if len(old) != 1 or len(new) != 1:
        return None
    a, b = old[0], new[0]
    if (a.scalar('RefDes') != b.scalar('RefDes')
            or any(_xml_key(a, name) != _xml_key(b, name) for name in ('Id', 'Side', 'Type'))):
        return None
    if side := angle['side']:
        if label := angle['label']:
            path = label+'Marking/'+side
        else:
            path = f"AddFields[1]/AddField[{angle['custom']}]"
            first, last = (row.select(path) for row in (a, b))
            if len(first) != 1 or len(last) != 1 or (
                _xml_contents(first[0], omit_elements=('Silk', 'Assy'))
                != _xml_contents(last[0], omit_elements=('Silk', 'Assy'))
            ):
                return None
            a, b = first[0], last[0]
            path = side
        first, last = (row.select(path) for row in (a, b))
        if len(first) != 1 or len(last) != 1:
            return None
        a, b = first[0], last[0]
        if any(_xml_key(a, name) != _xml_key(b, name) for name in ('Show', 'Align', 'Horz', 'Vert')):
            return None
    first, last = (_xml_attribute(row, 'Angle') for row in (a, b))
    if first is not None and last is not None and first.path == last.path and _number_equals(last.values[0], saved):
        return last.path+'/@0'
    return None


def pcb_xml_serialized_grid(before, after, values):
    unit = before.metadata.get('units')
    if unit is None or unit != after.metadata.get('units'):
        return {}
    units = LengthUnits(unit)
    grid_rules = {}
    cached = None

    for path, saved in values.items():
        if (stack := _PCB_STACK_ROW.match(path)) is not None:
            name = path.rsplit('/', 1)[1]
            path = '/Source[1]'+stack[0]+'/Material[1]'
            expected, actual = before.select(path), after.select(path)
            if len(expected) == len(actual) == 1:
                a, b = expected[0], actual[0]
                if (_xml_key(a.parent, 'Lay') == _xml_key(b.parent, 'Lay')
                        and _xml_contents(a, omit=_PCB_STACK_UNITS) == _xml_contents(b, omit=_PCB_STACK_UNITS)):
                    old, new = _xml_attribute(a, name), _xml_attribute(b, name)
                    target = saved if _PCB_STACK_UNITS[name] == 'ratio' else units.from_shared(saved)
                    if old is not None and new is not None and _number_equals(new.values[0], target):
                        grid_rules[new.path+'/@0'] = _PCB_STACK_GRID
            continue

        if _PCB_RULE_LENGTH.fullmatch(path):
            owner, _, name = path.rpartition('/')
            old, new = (document.select('/Source[1]'+owner) for document in (before, after))
            if len(old) == len(new) == 1:
                previous, field = _xml_attribute(old[0], name), _xml_attribute(new[0], name)
                if previous is not None and field is not None and _number_equals(field.values[0], units.from_shared(saved)):
                    grid_rules[field.path+'/@0'] = _PCB_RULE_GRID
            continue

        if (pad := _PCB_PAD_ANGLE.fullmatch(path)) is not None:
            if cached is None:
                cached = _pcb_xml_patterns(before), _pcb_xml_patterns(after)
            if (field := _pcb_xml_pad_angle(pad, cached, saved)) is not None:
                grid_rules[field] = PCB_PAD_ANGLE_GRID
            continue

        if (angle := _PCB_PLACEMENT_ANGLE.fullmatch(path)) is not None:
            if (field := _pcb_xml_placement_angle(before, after, angle, saved)) is not None:
                grid_rules[field] = PCB_PLACEMENT_ANGLE_GRID
            continue

        drawing = _PCB_CACHED_DRAWING.match(path)
        if drawing is None:
            continue
        if cached is None:
            cached = _pcb_xml_patterns(before), _pcb_xml_patterns(after)
        key = int(drawing['slot']), int(drawing['definition'])
        old, new = (patterns.get(key) for patterns, _ in cached)
        if (old is None or new is None or old.path != new.path
                or _xml_key(old, 'PatternStyle') != _xml_key(new, 'PatternStyle')):
            continue
        libraries = old.parent.parent, new.parent.parent
        if any(library.scalar('Units', unit) != unit for library in libraries):
            continue
        point = _DRAWING_POINT.fullmatch(path[drawing.end():])
        shape = f"Shapes[1]/Shape[{drawing['shape']}]"
        a, b = old.select(shape), new.select(shape)
        if len(a) != 1 or len(b) != 1 or any(_xml_key(a[0], name) != _xml_key(b[0], name)
                                            for name in ('Type', 'Group', 'PadId', 'Layer')):
            continue
        old_points, new_points = (shape.child('Points') for shape in (a[0], b[0]))
        if old_points is None or new_points is None:
            continue
        first, last = old_points.children(), new_points.children()
        index, axis = int(point['point']) - 1, point['axis']
        if (len(first) != len(last) or not 0 <= index < len(first)
                or first[index].kind not in ('Item', 'Point') or first[index].path != last[index].path):
            continue
        prior = _xml_attribute(first[index], axis)
        field = _xml_attribute(last[index], axis)
        target = units.from_shared(-saved if axis == 'Y' else saved)
        if prior is not None and field is not None and _number_equals(field.values[0], target):
            grid_rules[field.path+'/@0'] = _PCB_CACHED_POINT_GRID
    return grid_rules


def _number_equals(value, expected):
    return type(value) in (int, float, Decimal) and Decimal(str(value)) == Decimal(str(expected))


def _standalone_xml_patterns(document):
    if document.metadata['source_format'] == 'libxml':
        return {node.path: node for node in document.select('/Library/Patterns/Pattern')}
    styles = defaultdict(list)
    for node in document.select('/Library/Library/Patterns/Pattern'):
        styles[_xml_key(node, 'PatternStyle')].append(node)
    patterns = {}
    for component in document.select('/Library/Components/Component'):
        part = component.child('Part')
        attachment = part.child('Pattern') if part is not None else None
        if attachment is None:
            continue
        found = styles[_xml_key(attachment, 'Style')]
        if len(found) == 1:
            patterns[component.path+'/Pattern[1]'] = found[0]
    return patterns


def _standalone_pattern_identity(row):
    return row.scalar('Name'), row.scalar('Name_Unique', '')


def _standalone_unnamed_path(earlier, saved):
    if earlier.keys() != saved.keys():
        return None
    roster = {}
    for path, pattern in earlier.items():
        name, unique = _standalone_pattern_identity(pattern)
        saved_name, saved_unique = _standalone_pattern_identity(saved[path])
        identity = name or '', unique
        if identity != (saved_name or '', saved_unique) or identity in roster or (not name and unique):
            return None
        roster[identity] = path
    return roster.get(('', ''))


def _standalone_pattern_identity_matches(earlier, saved, *, allow_unnamed):
    if earlier[0]:
        return earlier == saved
    return allow_unnamed and not any((*earlier, *saved))


def paired_standalone_xml_patterns(before, after, format, *, include_unnamed=False):
    if format == 'libxml':
        earlier, saved = (tree.select('/Library/Patterns/Pattern') for tree in (before, after))
        names = tuple(Counter(map(_standalone_pattern_identity, rows)) for rows in (earlier, saved))
        unnamed = None
        if include_unnamed and any(not name for name, _ in names[0]):
            unnamed = _standalone_unnamed_path(*({row.path: row for row in rows} for rows in (earlier, saved)))
        for old, new in zip(earlier, saved):
            key = _standalone_pattern_identity(old)
            named_match = key[0] and key == _standalone_pattern_identity(new) and names[0][key] == names[1][key] == 1
            if old.path == unnamed or named_match:
                yield old, new
        return

    earlier, saved = map(_elixml_attachments, (before, after))
    for owners in earlier.keys() & saved.keys():
        old, first_users = earlier[owners]
        new, last_users = saved[owners]
        first, last = ([_elixml_component_pad_users(row)[0] for row in rows] for rows in (first_users, last_users))
        if None not in first and first == last:
            yield old, new


def _xml_unique_keys(document, path, attribute):
    rows_by_key = defaultdict(list)
    for row in document.select(path):
        rows_by_key[_xml_key(row, attribute)].append(row)
    return {key: rows[0] for key, rows in rows_by_key.items() if isinstance(key, str) and key and len(rows) == 1}


def _xml_pad_styles(document, library):
    return _xml_unique_keys(document, library+'/PadStyles/PadStyle', 'Name')


def _standalone_xml_pad_pairs(before, after, *, anchor_units=None):
    first, last = (_xml_records(row, 'Pads', 'Pad') for row in (before, after))
    if len(first) != len(last) or not first:
        return ()
    ids = tuple(_xml_key(row, 'Id') for row in first)
    labels = tuple(row.scalar('Number', '') for row in first)
    if labels != tuple(row.scalar('Number', '') for row in last):
        return ()
    if (ids == tuple(_xml_key(row, 'Id') for row in last) and len(set(ids)) == len(ids)
            and all(type(key) is int and key >= 0 for key in ids)):
        return zip(first, last, strict=True)
    keys = _xml_numbered_pad_keys(first, last, compact=False, anchor_units=anchor_units)
    if keys is None:
        return ()
    old_users, new_users = (_xml_footprint_pad_users(row, relative=True, terminal_owner_keys=True)
                            for row in (before, after))
    maps = tuple({key: position for position, key in enumerate(sequence)} for sequence in keys)
    if old_users.keys() != new_users.keys() or _xml_local_selector_changes(old_users, new_users, *maps) is None:
        return ()
    return zip(first, last, strict=True)


def standalone_xml_pad_projection(before, after, format, *, footprint_matches=None):
    """Verify default-pad membership and displayed position on the same saved pad."""
    profiles = tuple(tree.metadata.get('source_version') for tree in (before, after))
    if not all(version in ('4.3.0.5', '4.9.5.0', '5.3.5.1') for version in profiles):
        return None
    anchor_units = _xml_display_units(before, after)
    units_changed = anchor_units is not None and anchor_units[0].units != anchor_units[1].units
    membership_changed = '5.3.5.1' in profiles and profiles[0] != profiles[1]
    if not units_changed and not membership_changed:
        return None
    scope = '/Library/Library' if format == 'elixml' else '/Library'
    style_tables = tuple(_xml_pad_styles(tree, scope) for tree in (before, after))
    if not all(style_tables):
        return None
    matches = (paired_standalone_xml_patterns(before, after, format, include_unnamed=True)
               if footprint_matches is None else footprint_matches)
    allow_unnamed = format == 'libxml' and footprint_matches is None
    legacy = 1 - profiles.index('5.3.5.1') if membership_changed else None
    fields, positions = set(), set()
    for old, new in matches:
        identity = _standalone_pattern_identity(old)
        if (footprint_matches is None and old.path != new.path) or not _standalone_pattern_identity_matches(
                identity, _standalone_pattern_identity(new), allow_unnamed=allow_unnamed):
            continue
        defaults = tuple(row.children('DefPad') for row in (old, new))
        default_keys = tuple(_xml_key(rows[0], 'Style') if len(rows) == 1 else None for rows in defaults)
        have_defaults = all(key in styles for key, styles in zip(default_keys, style_tables, strict=True))
        origins = tuple(row.child('Origin') for row in (old, new))
        framed_axes = ()
        if units_changed and None not in origins and _xml_key(old, 'Type') == _xml_key(new, 'Type'):
            framed_axes = tuple(axis for axis in 'XY' if _xml_same_length(*origins, axis, anchor_units))
        for a, b in _standalone_xml_pad_pairs(old, new, anchor_units=anchor_units):
            keys = tuple(_xml_key(pad, 'Style') for pad in (a, b))
            if not all(key in styles for key, styles in zip(keys, style_tables, strict=True)):
                continue
            if framed_axes and all(_xml_key(a, name) == _xml_key(b, name) for name in ('Angle', 'Locked', 'Side', 'Group')):
                positions.update(_xml_attribute(a, axis).path+'/@0' for axis in framed_axes
                                 if _xml_same_length(a, b, axis, anchor_units))
            if legacy is not None and have_defaults:
                previous, current = (a, b) if legacy == 0 else (b, a)
                member = _xml_key(current, 'DefStyle')
                if previous.child('DefStyle') is None and member is (keys[legacy] == default_keys[legacy]):
                    fields.add(a.path+'/DefStyle[1]')

    def rule_for_path(path):
        if path in positions:
            return 'standalone-xml-pad-position-units'
        if '/DefStyle[1]' in path:
            if path in fields or (path.endswith(('/@0', '/@content')) and path.rsplit('/', 1)[0] in fields):
                return 'standalone-xml-explicit-pad-membership'
        return None

    return rule_for_path if fields or positions else None


def _standalone_xml_style_uses(document, pattern_paths):
    root = '/Library' if document.metadata['source_format'] == 'libxml' else '/Library/Library'
    styles = _xml_pad_styles(document, root)
    uses = {}
    for path, pattern in _standalone_xml_patterns(document).items():
        if path in pattern_paths:
            selectors = (pattern.child('DefPad'), *_xml_records(pattern, 'Pads', 'Pad'))
            for ordinal, selector in enumerate(selectors):
                if selector is not None and (style := styles.get(_xml_key(selector, 'Style'))) is not None:
                    uses[path, ordinal] = selector, style
    return uses


def _standalone_xml_pad_styles(document, pattern_paths):
    return {key: style for key, (_, style) in _standalone_xml_style_uses(document, pattern_paths).items()}


def _lost_xml_default_membership(left, right, *, format):
    result = {}
    pad_path = {'dipxml': _PCB_XML_PAD, 'dchxml': _DCHXML_PLACED_PAD_PATH}.get(format, _STANDALONE_PAD)
    for path in left.keys() & right.keys():
        if (path.endswith('/Standard') and left[path] == ('boolean', '', True)
                and right[path] == ('boolean', '', False)
                and (pad := pad_path.fullmatch(path.removesuffix('/Standard'))) is not None
                and (format != 'dipxml' or pad['slot'] is not None)):
            result[pad[0]] = pad[0].rpartition('/Pads[1]/')[0]
    return result


def _legacy_xml_default_selections(document, pads):
    format = document.metadata.get('source_format')
    versions = LEGACY_PCB_PAD_MEMBERSHIP_PROFILES if format == 'dipxml' else _LEGACY_FOOTPRINT_XML_PROFILES
    if (format not in ('libxml', 'elixml', 'dipxml', 'dchxml')
            or document.metadata.get('source_version') not in versions):
        return {}
    scope = {'libxml': '/Library', 'elixml': '/Library/Library'}.get(format, '/Source/Library/Library')
    styles = _xml_pad_styles(document, scope)
    if format == 'dipxml':
        patterns, _ = _pcb_xml_patterns(document)
    elif format == 'dchxml':
        placements = {owner.removesuffix('/Pattern[1]') for owner in pads.values()}
        patterns = {owner+'/Pattern[1]': pattern
                    for owner, (_, pattern) in _dchxml_placed_patterns(document, placements).items()}
    else:
        patterns = _standalone_xml_patterns(document)
    selections = {}
    for pad, owner in pads.items():
        if format == 'dipxml':
            match = _PCB_XML_PAD.fullmatch(pad)
            pattern = patterns.get((int(match['slot']), int(match['definition'])))
        else:
            pattern = patterns.get(owner)
        if pattern is None:
            continue
        defaults = pattern.children('DefPad')
        if format == 'dchxml':
            index = int(_DCHXML_PLACED_PAD_PATH.fullmatch(pad)['pad']) - 2
            rows = _xml_records(pattern, 'Pads', 'Pad')
            selectors = rows[index:index+1] if index >= 0 else ()
        else:
            selectors = document.select(pattern.path+pad[len(owner):])
        if len(selectors) != 1 or len(defaults) != 1 or selectors[0].child('DefStyle') is not None:
            continue
        default, chosen = (styles.get(_xml_key(row, 'Style')) for row in (defaults[0], selectors[0]))
        if default is not None and chosen is not None:
            selections[pad] = selectors[0], default, chosen
    return selections


def equivalent_standalone_pad_style_side(before_pad, after_pad, before_style, after_style, *, with_terminals=False):
    """The pad's explicit side selects the same symmetric analytic copper."""
    side = _xml_key(before_pad, 'Side')
    original_side, saved_side = (_xml_key(style, 'Side') or 'Top' for style in (before_style, after_style))
    if (before_pad.kind != 'Pad' or after_pad.kind != 'Pad' or side not in ('Top', 'Bottom')
            or side != _xml_key(after_pad, 'Side')
            or {original_side, saved_side} != {'Top', 'Bottom'}
            or _xml_key(before_style, 'Type') != _xml_key(after_style, 'Type')):
        return False
    stacks = tuple(style.child('MainStack') for style in (before_style, after_style))
    if any(stack is None for stack in stacks):
        return False
    shape = _xml_key(stacks[0], 'Shape')
    if (shape not in ('Ellipse', 'Obround', 'Rectangle') or _xml_key(stacks[1], 'Shape') != shape
            or any(_xml_key(stack, 'XOff') not in (0, None) or
                   any(row.kind != 'Points' and xml.syntax_role(row) != 'attribute' for row in stack.children())
                   for stack in stacks)):
        return False
    allowed = ('MainStack', 'MaskPaste', 'Terminals') if with_terminals else ('MainStack', 'MaskPaste')
    for style in (before_style, after_style):
        if any(node.kind not in allowed and xml.syntax_role(node) != 'attribute'
               for node in style.children()):
            return False
        mask = style.child('MaskPaste')
        if mask is not None:
            if any(xml.syntax_role(row) != 'attribute' for row in mask.children()):
                return False
            for mode in ('Mask', 'Paste'):
                top, bottom = (_xml_key(mask, face+mode) or 'Common' for face in ('Top', 'Bot'))
                if top != bottom or top == 'Segments':
                    return False
    return True


def reflected_surface_terminals(before_pad, after_pad, before_style, after_style, *, allow_polygon=False):
    """Match terminal rows under the pad's unchanged explicit side."""
    styles = before_style, after_style
    if not equivalent_standalone_pad_style_side(before_pad, after_pad, *styles, with_terminals=True):
        return ()
    for style in styles:
        stacks = style.children('MainStack')
        if len(stacks) != 1 or _xml_key(style, 'Type') != 'Surface' or _xml_key(stacks[0], 'Shape') != 'Rectangle':
            return ()
    tables = [style.children('Terminals') for style in styles]
    if any(len(table) != 1 for table in tables):
        return ()
    old, new = (table[0].children() for table in tables)
    if len(old) != len(new) or any(table[0].values for table in tables):
        return ()
    pairs = tuple(zip(old, new))
    for first, last in pairs:
        shape = _xml_key(first, 'Shape')
        polygon = allow_polygon and shape == 'Polygon'
        if ((shape != 'Rectangle' and not polygon)
                or any(row.kind != 'Terminal' or _xml_key(row, 'Shape') != shape
                       or _xml_key(row, 'Angle') != 0
                       or any(not (polygon and child.kind == 'Points') and xml.syntax_role(child) != 'attribute'
                              for child in row.children())
                       for row in (first, last))
                or _xml_contents(first, ('X', 'Y', 'Width', 'Height'), omit_elements=('Points',))
                != _xml_contents(last, ('X', 'Y', 'Width', 'Height'), omit_elements=('Points',))):
            return ()
        if polygon:
            if any(len(row.children('Points')) != 1 for row in (first, last)):
                return ()
            a, b = map(_xml_contour_vertices, (first, last))
            if a is None or b is None or len(a) < 3 or len(a) != len(b):
                return ()
        elif any(row.child('Points') is not None for row in (first, last)):
            return ()
    return pairs


def _legacy_xml_default_contour_split(default, chosen, *, equivalent_side=False, style_fields=()):
    earlier, saved = (style.children('MainStack') for style in (default, chosen))
    if len(earlier) != 1 or len(saved) != 1:
        return False
    earlier, saved = earlier[0], saved[0]
    points = saved.children('Points')
    omitted = ('Name', 'Side', *style_fields) if equivalent_side else ('Name', *style_fields)
    return (len(points) == 1 and bool(points[0].children()) and not earlier.children('Points')
            and _xml_key(earlier, 'Shape') in ('Ellipse', 'Obround', 'Rectangle', 'D-shape')
            and _xml_contents(earlier) == _xml_contents(saved, omit_elements=('Points',))
            and _xml_contents(default, omitted, omit_elements=('MainStack',))
            == _xml_contents(chosen, omitted, omit_elements=('MainStack',)))


def _legacy_xml_round_height_split(default, chosen, *, retained_contour=False):
    heights = tuple(_xml_attribute(row, 'HoleH') for row in (default, chosen))
    if (any(_xml_key(row, 'Type') != 'Through' or _xml_key(row, 'HoleType') not in (None, 'Round')
            for row in (default, chosen))
            or any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                   or token.values[0] < 0 for token in heights)
            or heights[0].values == heights[1].values):
        return False
    if retained_contour:
        return _legacy_xml_default_contour_split(default, chosen, style_fields=('HoleH',))
    return _xml_contents(default, ('Name', 'HoleH')) == _xml_contents(chosen, ('Name', 'HoleH'))


def _legacy_xml_round_drill_split(default, chosen, *, surface=True):
    fields = ('Hole', 'HoleH')
    drills = tuple(tuple(_xml_attribute(row, field) for field in fields) for row in (default, chosen))
    kind = 'Surface' if surface else 'Through'
    if (any(_xml_key(row, 'Type') != kind or _xml_key(row, 'HoleType') not in (None, 'Round')
            for row in (default, chosen))
            or any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                   or token.values[0] < 0 for pair in drills for token in pair)):
        return False
    original, saved = (tuple(field.values[0] for field in pair) for pair in drills)
    distinct = original != saved if surface else saved[0] > 0 and original[0] != saved[0]
    return distinct and _xml_contents(default, ('Name', *fields)) == _xml_contents(chosen, ('Name', *fields))


def _legacy_xml_preserved_round_drills(before, after, path, owner, default, chosen, units, *, surface,
                                       allow_zero_default=False):
    for model_path, style in ((path, chosen), (owner, default)):
        original, written = (doc.select(model_path) for doc in (before, after))
        if len(original) != 1 or len(written) != 1:
            return False
        source, saved = original[0], written[0]
        identity = ('Name', 'StringNumber', 'Sided', 'PadShape_New') if model_path == path else ('Name', 'PadShape')
        if any(source.get(name) != saved.get(name) for name in identity):
            return False
        if any(record.get('PadHoleType') != 0 or record.get('SurfacePad') is not surface for record in (source, saved)):
            return False
        for field in ('PadHole', 'PadHoleH'):
            value = source.get(field)
            token = _xml_attribute(style, _XML_DRILL_FIELDS[field])
            zero_default = allow_zero_default and model_path == owner and value == 0
            if (value is None or token is None or (not surface and field == 'PadHole' and value <= 0 and not zero_default)
                    or not _exact_xml_length(token, value, saved.get(field), units)):
                return False
    return True


def _legacy_pcb_preserved_through_drill(before, after, pad, owner, selector, default, chosen, units):
    if (not _legacy_xml_round_drill_split(default, chosen, surface=False)
            or not _legacy_xml_preserved_round_drills(before, after, pad, owner, default, chosen, units,
                                                     surface=False, allow_zero_default=True)):
        return False
    old, new = (document.one(pad) for document in (before, after))
    key = _xml_key(selector, 'Id')
    stack = chosen.child('MainStack')
    if (stack is None or type(key) is not int or key < 0 or new.get('Id') != key
            or old.get('Id') not in (None, key) or new['StringNumber'] != (selector.scalar('Number', '') or '')
            or new['Name'] != (selector.scalar('Note', '') or '')
            or _xml_key(selector, 'Side') != ('Bottom' if new['Sided'] else 'Top')
            or old.get('PadAngle') != new.get('PadAngle')
            or {(ref.source.path, ref.name) for ref in old.incoming()} != {(ref.source.path, ref.name) for ref in new.incoming()}):
        return False
    lengths = ((stack, 'Width', 'PadWidth_New', 1), (stack, 'Height', 'PadHeight_New', 1),
               (selector, 'X', 'X', 1), (selector, 'Y', 'Y', -1))
    return all(_exact_xml_length(_xml_attribute(row, attr), old[field], new[field], units, sign)
               for row, attr, field, sign in lengths)


def _legacy_pcb_reference_through_style(reference, written, source_pad, units, verified_pad_fields):
    drill_fields = ('Name', 'Hole', 'HoleH', 'HoleType')
    earlier, saved = (style.child('MainStack') for style in (reference, written))
    if earlier is None or saved is None:
        return False
    equivalent_lengths = set()
    for attribute, field in (('Width', 'PadWidth_New'), ('Height', 'PadHeight_New')):
        first, last = (_xml_attribute(stack, attribute) for stack in (earlier, saved))
        value = source_pad[field]
        if (first is not None and _exact_xml_length(last, value, value, units)
                and (verified_pad_fields.get(source_pad.path+'/'+field) == _PCB_XML_STACK_SIZE_PRINT
                     or (first.arguments[0].kind == 'number' and not first.arguments[0].unit
                         and units.to_shared(first.values[0]) == value))):
            equivalent_lengths.update((first.path, last.path))
    return (_xml_contents(reference, drill_fields, omit_paths=equivalent_lengths)
            == _xml_contents(written, drill_fields, omit_paths=equivalent_lengths))


def _legacy_xml_split_corners(default, chosen):
    stacks = tuple(style.children('MainStack') for style in (default, chosen))
    if any(len(rows) != 1 for rows in stacks):
        return ()
    a, b = (rows[0] for rows in stacks)
    if any(_xml_key(stack, 'Shape') != 'Rectangle' or stack.child('Points') is not None for stack in (a, b)):
        return ()
    corners = tuple(_xml_attribute(stack, 'Corner') for stack in (a, b))
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
           or not 0 <= token.values[0] <= 100 for token in corners):
        return ()
    if (corners[0].values == corners[1].values or _xml_contents(a, ('Corner',)) != _xml_contents(b, ('Corner',))
            or _xml_contents(default, ('Name',), omit_elements=('MainStack',))
            != _xml_contents(chosen, ('Name',), omit_elements=('MainStack',))):
        return ()
    return corners


def _legacy_xml_preserved_pad_corners(before, after, pad, owner, selector, default, chosen):
    corners = _legacy_xml_split_corners(default, chosen)
    if not corners:
        return False
    for path, token in zip((owner, pad), corners):
        earlier, written = (doc.select(path) for doc in (before, after))
        if len(earlier) != 1 or len(written) != 1:
            return False
        source, saved = earlier[0], written[0]
        identity = ('Name', 'StringNumber', 'SurfacePad', 'Sided', 'PadShape_New') if path == pad else ('Name', 'PadShape')
        if any(source.get(field) != saved.get(field) for field in identity):
            return False
        if not all(_number_equals(record.get('PadCorner'), token.values[0]) for record in (source, saved)):
            return False
        if path == pad and saved.get('StringNumber') != selector.scalar('Number'):
            return False
    return True


def _legacy_xml_round_diameter_matches(earlier, saved, pad, unit, left, right, input_delta):
    a, b = (_xml_attribute(style, 'Hole') for style in (earlier, saved))
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit or token.values[0] <= 0
           for token in (a, b)):
        return False
    field = pad+'/PadHole'
    if a.values == b.values:
        return left.get(field) == right.get(field) and input_delta[0].get(field) == input_delta[1].get(field)
    return unit == 'inch' and reference_xml_retained_length(
        earlier, saved, 'Hole', 1, pad, LengthUnits(unit), 6, left, right, input_delta, model_field='PadHole') is not None


def _legacy_xml_preserved_vertices(before, after, pad, default, chosen, input_delta, units, *, equivalent_side=False,
                                   style_fields=()):
    if not _legacy_xml_default_contour_split(default, chosen, equivalent_side=equivalent_side, style_fields=style_fields):
        return None
    original, written = (doc.select(pad) for doc in (before, after))
    if len(original) != 1 or len(written) != 1:
        return None
    a, b = original[0], written[0]
    identity = ('Name', 'StringNumber', 'SurfacePad', 'PadShape_New')
    if equivalent_side:
        identity += ('Sided',)
    if any(a.get(field) != b.get(field) for field in identity):
        return None
    vertices = b.select('PadPoints_New/pt')
    if len(vertices) != len(a.select('PadPoints_New/pt')):
        return None
    table = pad+'/PadPoints_New[1]'
    facts = {}
    for index, vertex in enumerate(vertices, 1):
        point = f'{table}/pt[{index}]'
        facts[point+'/@record'] = ('record', '', 'Point')
        for axis in ('X', 'Y'):
            facts[point+'/'+axis] = ('number', 'shared length', vertex.get(axis))
    if _verified_inactive_contour(default, chosen, table, facts, input_delta, units) is not None:
        return facts
    return None


def legacy_xml_default_membership(before, after, left, right, owners, data, *, family, format):
    """Verify why older XML selected a distinct style and lost default membership."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {pad: pattern for pad, pattern in _lost_xml_default_membership(left, right, format=format).items()
                  if (pad if format == 'dchxml' else pattern) in owners}
    if not candidates:
        return {}
    rules = {}
    document = load_text_source(data, format=format, family=family, retain_source=False)
    unit = document.metadata.get('units')
    if unit is None:
        return {}
    units = LengthUnits(unit)
    for pad, (selector, default, chosen) in _legacy_xml_default_selections(document, candidates).items():
        name = candidates[pad]+'/Name'
        if left.get(name) != right.get(name):
            continue
        if format == 'dchxml':
            selected = after.select(pad)
            if (len(selected) != 1 or selected[0].get('StringNumber') != selector.scalar('Number')
                    or selected[0].get('Id') != _xml_key(selector, 'Id')):
                continue
        equivalent_side = format in ('elixml', 'libxml') and equivalent_standalone_pad_style_side(
            selector, selector, default, chosen)
        arguments = before, after, pad, candidates[pad], default, chosen, units
        if (format in ('elixml', 'libxml', 'dipxml') and _legacy_xml_round_drill_split(default, chosen)
                and _legacy_xml_preserved_round_drills(*arguments, surface=True)):
            rules[pad+'/Standard'] = (_PCB_XML_SURFACE_DRILL_MEMBERSHIP if format == 'dipxml'
                                      else _LEGACY_XML_SURFACE_DRILL_MEMBERSHIP)
            continue
        if format == 'dipxml' and _legacy_pcb_preserved_through_drill(
                before, after, pad, candidates[pad], selector, default, chosen, units):
            rules[pad+'/Standard'] = _PCB_XML_THROUGH_DRILL_MEMBERSHIP
            continue
        membership = f'{format}-legacy-default-membership'
        style_fields = ()
        if format in ('elixml', 'libxml'):
            round_height = _legacy_xml_round_height_split(default, chosen)
            round_height_with_contour = not round_height and _legacy_xml_round_height_split(
                default, chosen, retained_contour=True)
            if (round_height or round_height_with_contour) and _legacy_xml_preserved_round_drills(*arguments, surface=False):
                if round_height:
                    rules[pad+'/Standard'] = _LEGACY_XML_ROUND_DRILL_MEMBERSHIP
                    continue
                membership = _LEGACY_XML_ROUND_DRILL_MEMBERSHIP
                style_fields = ('HoleH',)
            if _legacy_xml_preserved_pad_corners(before, after, pad, candidates[pad], selector, default, chosen):
                rules[pad+'/Standard'] = _LEGACY_XML_CORNER_MEMBERSHIP
                continue
        if (facts := _legacy_xml_preserved_vertices(before, after, pad, default, chosen, (left, right), units,
                                                   equivalent_side=equivalent_side, style_fields=style_fields)) is not None:
            rules[pad+'/Standard'] = membership
            contour_rule = {'dipxml': 'pcb-xml-preserved-inactive-contour', 'dchxml': _DCHXML_INACTIVE_CONTOUR}.get(
                format, _STANDALONE_INACTIVE_CONTOUR)
            rules.update(dict.fromkeys(facts.keys() & right.keys(), contour_rule))
    return rules


def pcb_xml_reference_default_membership(before, after, left, right, input_delta, *, original, actual, verified_pad_fields):
    if original is None:
        return {}, {}
    source, output = input_delta
    candidates = {pad: pattern for pad, pattern in _lost_xml_default_membership(left, right, format='dipxml').items()
                  if source.get(pad+'/Standard') == left[pad+'/Standard']
                  and output.get(pad+'/Standard') == right[pad+'/Standard']}
    if not candidates:
        return {}, {}
    version, unit = _same_pcb_xml_placement_units(before, after)
    if version not in LEGACY_PCB_PAD_MEMBERSHIP_PROFILES or unit is None:
        return {}, {}
    earlier, saved = (_legacy_xml_default_selections(document, candidates) for document in (before, after))
    units = LengthUnits(unit)
    verified_drills = {path for path, rule in verified_pad_fields.items() if rule == _PCB_XML_INACTIVE_DRILL}
    drill_fields = ('Name', 'Hole', 'HoleH', 'HoleType')
    rules = {}
    for pad in earlier.keys() & saved.keys():
        a, default, selected = earlier[pad]
        b, written_default, written_style = saved[pad]
        stack = default.child('MainStack')
        notes = ('Note',) if verified_pad_fields.get(pad+'/Name') == _PCB_XML_CACHED_PAD_NOTE else ()
        attrs = ('Id', 'Style', 'X', 'Y', 'Angle')
        if (default.path != selected.path or stack is None or stack.child('Points') is not None
                or not _same_xml_id(a, b)
                or _xml_contents(a, attrs, omit_elements=notes) != _xml_contents(b, attrs, omit_elements=notes)):
            continue
        physical = candidates[pad]
        symbol = physical.removesuffix('/Pattern[1]')+'/Part[1]'
        if (not _pcb_owner_unchanged(left, right, input_delta, physical, ('Name', '@record'))
                or not _pcb_owner_unchanged(left, right, input_delta, symbol, ('Name', 'RefDes', 'PartName', 'PartType'))):
            continue
        if (version == '4.3.0.5' and _xml_key(default, 'HoleType') is None
                and _xml_contents(default, drill_fields) == _xml_contents(written_default, drill_fields)
                and _same_pcb_pad(pad+'/Standard', left, right, ignore=('Name',) if notes else ())
                and _same_pcb_pad(pad+'/Standard', source, output)
                and _legacy_xml_round_drill_split(written_default, written_style)
                and _legacy_xml_surface_drills_match_reference(default, written_default, written_style,
                                                                physical, pad, verified_drills)
                and _legacy_xml_preserved_round_drills(original, actual, pad, physical, written_default,
                                                        written_style, units, surface=True)):
            rules[pad+'/Standard'] = _PCB_XML_SURFACE_DRILL_MEMBERSHIP
            continue
        if (version == '4.3.0.5' and _xml_key(default, 'Type') == 'Through' and _xml_key(default, 'HoleType') == 'Round'
                and _xml_key(default, 'HoleH') is None
                and (_xml_key(default, 'Hole') == _xml_key(written_style, 'Hole')
                     or verified_pad_fields.get(pad+'/PadHole') == _PCB_XML_ROUND_DRILL_PRINT)
                and _same_pcb_pad(pad+'/Standard', left, right, ignore=('Name',) if notes else ())
                and _same_pcb_pad(pad+'/Standard', source, output)
                and _legacy_pcb_preserved_through_drill(original, actual, pad, physical, b,
                                                        written_default, written_style, units)
                and _legacy_pcb_reference_through_style(default, written_style, original.one(pad), units,
                                                        verified_pad_fields)):
            rules[pad+'/Standard'] = _PCB_XML_THROUGH_DRILL_MEMBERSHIP
            continue
        written_stack = written_default.child('MainStack')
        if (written_stack is None or _xml_key(stack, 'Shape') != _xml_key(written_stack, 'Shape')
                or _legacy_xml_preserved_vertices(
                    original, actual, pad, written_default, written_style, input_delta, units) is None):
            continue
        rules[pad+'/Standard'] = 'dipxml-legacy-default-membership'
    return rules, {}


def _legacy_xml_surface_drills_match_reference(reference, default, chosen, owner, pad, verified):
    if (_xml_key(reference, 'Type') != 'Surface'
            or any(_xml_attribute(reference, field) is not None for field in ('Hole', 'HoleH'))):
        return False
    return all(_xml_attribute(style, _XML_DRILL_FIELDS[field]).values[0] == 0 or path+'/'+field in verified
               for path, style in ((owner, default), (pad, chosen))
               for field in ('PadHole', 'PadHoleH'))


def _legacy_xml_reference_membership(before, after, left, right, input_delta, style_rules, pad_keys):
    saved_vertices = {match['owner'] for path, rule in style_rules.items()
                      if rule == _STANDALONE_INACTIVE_CONTOUR
                      and (match := _STANDALONE_CONTOUR.match(path)) is not None}
    saved_drills = {path for path, rule in style_rules.items() if rule == _STANDALONE_INACTIVE_DRILL}
    if not saved_vertices and not saved_drills:
        return {}
    candidates = {pad: pattern for pad, pattern in _lost_xml_default_membership(left, right,
                            format=before.metadata.get('source_format')).items()
                  if (pad in saved_vertices or pad+'/PadHoleH' in saved_drills or pad+'/PadHole' in saved_drills)
                  and input_delta[0].get(pad+'/Standard') == left[pad+'/Standard']
                  and input_delta[1].get(pad+'/Standard') == right[pad+'/Standard']}
    if not candidates:
        return {}
    earlier, saved = (_legacy_xml_default_selections(document, candidates) for document in (before, after))
    format = after.metadata['source_format']
    rekeyed = None
    rules = {}
    for pad in earlier.keys() & saved.keys():
        a, default, chosen = earlier[pad]
        b, written_default, written_style = saved[pad]
        equivalent_side = equivalent_standalone_pad_style_side(a, b, written_default, written_style)
        if default.path != chosen.path:
            continue
        if (pad+'/PadHoleH' in saved_drills
                and (_legacy_xml_round_height_split(written_default, written_style)
                     or (pad in saved_vertices and _legacy_xml_round_height_split(written_default, written_style,
                                                                                 retained_contour=True)))
                and _legacy_xml_round_diameter_matches(chosen, written_style, pad, after.metadata.get('units'),
                                                       left, right, input_delta)):
            rule = _LEGACY_XML_ROUND_DRILL_MEMBERSHIP
        elif (_legacy_xml_round_drill_split(written_default, written_style)
              and _legacy_xml_surface_drills_match_reference(chosen, written_default, written_style,
                                                             candidates[pad], pad, saved_drills)):
            rule = _LEGACY_XML_SURFACE_DRILL_MEMBERSHIP
        elif pad in saved_vertices and _legacy_xml_default_contour_split(
                written_default, written_style, equivalent_side=equivalent_side):
            rule = f'{format}-legacy-default-membership'
        else:
            continue
        if _xml_contents(a, ('Id', 'Style', 'X', 'Y', 'Angle')) != _xml_contents(b, ('Id', 'Style', 'X', 'Y', 'Angle')):
            continue
        if not _same_xml_id(a, b):
            if format == 'elixml':
                if rekeyed is None:
                    # Check the footprint and every selector before aligning changed keys.
                    rekeyed, _ = _elixml_pad_projections(before, after)
                ordinal = int(_STANDALONE_PAD.fullmatch(pad)['ordinal'])
                if ordinal not in rekeyed.get(candidates[pad], ()):
                    continue
            elif pad_keys.get(b.path+'/Id[1]/@0') != _LIBXML_PAD_KEYS:
                continue
        rules[pad+'/Standard'] = rule
    return rules


def _legacy_xml_reference_corner_membership(before, after, left, right, input_delta, printed, *,
                                            measured=None):
    """Account for legacy style membership when both authored corners survive."""
    format = before.metadata.get('source_format')
    profile = (format, before.metadata.get('source_version'), before.metadata.get('units'))
    if (format not in ('libxml', 'elixml') or profile[1] not in _LEGACY_FOOTPRINT_XML_PROFILES
            or profile != tuple(after.metadata.get(key) for key in ('source_format', 'source_version', 'units'))):
        return {}
    source, output = input_delta
    candidates = {pad: owner for pad, owner in _lost_xml_default_membership(left, right, format=format).items()
                  if source.get(pad+'/Standard') == left[pad+'/Standard']
                  and output.get(pad+'/Standard') == right[pad+'/Standard']}
    if not candidates:
        return {}

    units = LengthUnits('inch') if profile[2] == 'inch' else None

    def verified_length(path):
        if units is None or measured is None or measured.get(path) != _STANDALONE_XML_INCH_PRECISION:
            return False
        if '/PadTerminal[' in path and path.endswith(('/ShapeWidth', '/ShapeHeight')):
            return True
        # A retained length can acquire a different float on the round trip
        # through inches. Require that exact result and a stable next save.
        authored, saved = source.get(path), output.get(path)
        length = ('number', 'shared length')
        return (authored is not None and saved is not None and authored[:2] == saved[:2] == length
                and units.to_shared(units.from_shared(authored[2])) == saved[2]
                and units.to_shared(units.from_shared(saved[2])) == saved[2])

    def matching_body(first, last, name):
        omitted = (set(), set())
        for field in last.walk():
            if xml.syntax_role(field) != 'attribute':
                continue
            old_path = first.path + field.path[len(last.path):]
            proof = printed.get(_xml_wire_pair(old_path+'/@0', field.path+'/@0'))
            if proof in (_STANDALONE_XML_INCH_PRECISION, _STANDALONE_DRILL_DEFAULTS):
                omitted[0].add(old_path)
                omitted[1].add(field.path)
        return _xml_contents(first, (name,), omit_paths=omitted[0]) == _xml_contents(last, (name,), omit_paths=omitted[1])

    earlier, saved = (_legacy_xml_default_selections(tree, candidates) for tree in (before, after))
    footprints = tuple(_standalone_xml_patterns(tree) for tree in (before, after))
    pairs = {(first.path, last.path) for first, last in paired_standalone_xml_patterns(before, after, format)}
    changed = {path for path in source.keys() | output.keys()
               if source.get(path) != output.get(path) and not verified_length(path)}
    rules = {}
    for pad in earlier.keys() & saved.keys():
        a, default, chosen = earlier[pad]
        b, written_default, written_style = saved[pad]
        owner = candidates[pad]
        originals = tuple(table[owner] for table in footprints)
        if (default.path != chosen.path or written_default.path == written_style.path or not _same_xml_id(a, b)
                or tuple(pattern.path for pattern in originals) not in pairs
                or not matching_body(a, b, 'Style') or not matching_body(default, written_default, 'Name')):
            continue
        corners = _legacy_xml_split_corners(written_default, written_style)
        if not corners:
            continue
        default_fact, pad_fact = (('number', 'percent', float(token.values[0])) for token in corners)
        if (left.get(pad+'/PadCorner') != default_fact or right.get(pad+'/PadCorner') != pad_fact
                or any(path != pad+'/Standard' and path.startswith(pad+'/') for path in changed)
                or any(path.startswith(owner+'/Pad') and not path.startswith(owner+'/Pads[') for path in changed)):
            continue
        rules[pad+'/Standard'] = _LEGACY_XML_CORNER_MEMBERSHIP
    return rules


def _xml_measured_rounding(original, written, places, *, include_zero=False, reflected=False, allow_midpoint=False):
    old, new = original.arguments[0], written.arguments[0]
    if any(value.kind != 'number' or value.unit for value in (old, new)):
        return False
    return _xml_measurement_prints_as(old.value, new.value, places, include_zero=include_zero, reflected=reflected,
                                      allow_midpoint=allow_midpoint)


def _xml_measurement_prints_as(printed, measured, places, *, include_zero=False, reflected=False, allow_midpoint=False):
    scaled = decimal_scale(measured, places)
    if reflected:
        scaled = scaled.copy_negate()
    rounded = scaled.to_integral_value(rounding=ROUND_HALF_EVEN)
    if rounded == 0 and not include_zero:
        return False
    # Exact ties require a caller that verifies the authored coordinate.
    half = Decimal('0.5')
    if abs(scaled - rounded) == half:
        return allow_midpoint and abs(decimal_scale(printed, places) - scaled) == half
    return printed == decimal_scale(rounded, -places)


def reference_xml_retained_length(before, after, field, sign, owner, units, places, left, right, input_delta,
                                  *, model_field=None, positive=False, allow_equal=False, allow_midpoint=False, authored=None,
                                  read_field=_xml_attribute):
    """Verify a printed reference against both reopened values and the authored length."""
    old, new = (read_field(row, field) for row in (before, after))
    positive = positive or field in ('Width', 'LineWidth')
    if old is None or new is None:
        return None
    if old.values == new.values:
        if not allow_equal or any(value.kind != 'number' or value.unit for row in (old, new) for value in row.arguments):
            return None
    elif not _xml_measured_rounding(old, new, places, include_zero=not positive, allow_midpoint=allow_midpoint):
        return None
    printed, saved = (sign * float(row.values[0]) for row in (old, new))
    if positive and (printed <= 0 or saved <= 0):
        return None
    path = owner+'/'+(model_field or field)
    length = ('number', 'shared length')
    expected, actual = ((*length, units.to_shared(value)) for value in (printed, saved))
    if authored is None:
        source, output = input_delta
        authored = source.get(path, None if path in output else actual)
    if (authored is None or authored[:2] != length
            or units.from_shared(authored[2]) != saved or units.from_shared(actual[2]) != saved):
        return None
    if expected != actual and (left.get(path), right.get(path)) != (expected, actual):
        return None
    if expected == actual and (path in left or path in right):
        return None
    return path, new.path+'/@0', expected != actual


def pcb_xml_drc_size_limit_print(before, after, left, right, input_delta):
    """Verify the older XML print of the single all-layer DRC size row."""
    profile, unit = before.metadata.get('source_version'), before.metadata.get('units')
    if (profile != '4.3.0.5' or unit not in ('mm', 'mil') or after.metadata.get('source_version') != profile
            or after.metadata.get('units') != unit
            or not _pcb_owner_unchanged(left, right, input_delta, _PCB_DRC_SIZE_OWNER, ('@record', 'Layer'))
            or not _pcb_owner_unchanged(left, right, input_delta, _PCB_BOARD+'/DRC[1]', ('AllLayers', 'CheckSize'))):
        return {}, {}
    scope = '/Source/Board/DRC'
    active = tuple(tree.select(scope) for tree in (before, after))
    if any(len(rows) != 1 or _xml_key(rows[0], 'AllLayers') is not True for rows in active):
        return {}, {}
    sizes = tuple(tree.select(scope+'/LaySizes/LaySize') for tree in (before, after))
    if any(len(rows) != 1 or _xml_key(rows[0], 'Lay') != 0 for rows in sizes):
        return {}, {}

    (old,), (new,) = sizes
    units = LengthUnits(unit)
    modeled, serialized = {}, {}
    for field in _PCB_DRC_SIZE_FIELDS:
        evidence = reference_xml_retained_length(old, new, field, 1, _PCB_DRC_SIZE_OWNER, units, 4,
                                                 left, right, input_delta, positive=True)
        if evidence is not None:
            path, raw, changed = evidence
            if changed:
                modeled[path] = _PCB_DRC_SIZE_RULE
            serialized[raw] = _PCB_DRC_SIZE_RULE
    return modeled, serialized


def _xml_precision_pair(before, after, field, places=6, *, include_zero=False, reflected=False):
    original, written = (_xml_attribute(row, field) for row in (before, after))
    if original is None or written is None or original.values == written.values:
        return None
    if reflected and all(row.arguments[0].kind == 'number' and not row.arguments[0].unit for row in (original, written)):
        value = written.values[0]
        if original.values[0] == (value.copy_negate() if isinstance(value, Decimal) else -value):
            return original, written
    if _xml_measured_rounding(original, written, places, include_zero=include_zero, reflected=reflected):
        return original, written
    return None


def _xml_wire_pair(old, new):
    return old if old == new else (old, new)


def _xml_relative_style_rules(old, new, rules):
    return {_xml_wire_pair(old.path + path[len(new.path):], path): rule for path, rule in rules.items()}


_FOOTPRINT_DIMENSION_IDENTITY = ('Type', 'Group', 'Locked', 'Layer', 'Connected1', 'Connected2',
                                 'Attachment1', 'Attachment2', 'AttachmentContainer1', 'AttachmentContainer2',
                                 'Anchor1', 'Anchor2')
LIBXML_DETACHED_DIMENSION_SELECTORS = 'libxml-detached-dimension-selectors'


def libxml_detached_dimension_selectors(before, after, readbacks, side):
    """Follow numeric placeholders on an explicitly detached dimension endpoint."""
    if (any(_xml_key(row, 'Connected'+side) != 'None' for row in (before, after))
            or any(dimension.get(name+side) is not None for dimension in readbacks
                   for name in ('Attachment', 'AttachmentContainer', 'Anchor'))):
        return ()
    fields = tuple(name+side for name in ('Object', 'SubObject', 'Point'))
    previous, current = (tuple(_xml_key(row, name) for name in fields) for row in (before, after))
    if (current != (-1, -1, -1) or previous[0] != 0
            or any(type(value) is not int or value < 0 for value in previous)):
        return ()
    return tuple((_xml_attribute(before, name), _xml_attribute(after, name)) for name in fields)


def _footprint_xml_positions(pattern, owner):
    axes = {'X': {}, 'Y': {}}
    identities = set()

    def collect(row, prefix, raw_fields, names, stable=()):
        path = owner + prefix + '/'
        identities.update(path+field for field in stable)
        for axis, field, name in zip(axes, raw_fields, names):
            axes[axis][path+name] = _xml_attribute(row, field) if row is not None else None

    xy = ('X', 'Y')
    collect(pattern.child('Origin'), '', xy, ('OriginX', 'OriginY'),
            ('OriginCross', 'OriginCircle', 'OriginCommon', 'OriginCourtyard'))
    collect(pattern.child('Model3D'), '/Model3D[1]', ('IPC_XOff', 'IPC_YOff'), ('IPC_XOff', 'IPC_YOff'),
            ('Type', 'Units', 'Model3DFile', 'Model3DFile_Variable'))
    for collection, kind, stable in (
            ('Pads', 'Pad', ('StringNumber', 'Sided', 'Group')),
            ('Holes', 'Hole', ('Enabled', 'Locked', 'Group')),
            ('Dimensions', 'Dimension', _FOOTPRINT_DIMENSION_IDENTITY)):
        for i, row in enumerate(_xml_records(pattern, collection, kind), 1):
            prefix = f'/{collection}[1]/{kind}[{i}]'
            identities.update(owner+prefix+'/'+field for field in ('@record', *stable))
            fields = (('X1', 'Y1'), ('X2', 'Y2'), ('XD', 'YD')) if kind == 'Dimension' else (xy,)
            for pair in fields:
                collect(row, prefix, pair, pair)
    for i, row in enumerate(_xml_records(pattern, 'Shapes', 'Shape'), 1):
        prefix = f'/Shapes[1]/Shape[{i}]'
        identities.update(owner+prefix+'/'+name for name in ('@record', 'Type', 'Layer', 'Group', 'Pad', 'Locked', 'AllLayers'))
        points = row.child('Points')
        if points is not None:
            for j, vertex in enumerate(points.children(), 1):
                if vertex.kind not in ('Point', 'Item'):
                    return None
                collect(vertex, prefix+f'/Points_New[1]/pt[{j}]', xy, xy)
    return axes, identities


def _libxml_distinct_repeated_footprints(earlier, saved):
    """Distinguish repeated names by the complete six-place footprint anchors."""
    def repeated(patterns):
        groups = defaultdict(dict)
        for path, pattern in patterns.items():
            identity = _standalone_pattern_identity(pattern)
            if identity[0]:
                groups[identity][path] = pattern
        return {name: group for name, group in groups.items() if len(group) > 1}

    def anchors(pattern):
        indexed = _footprint_xml_positions(pattern, '')
        if indexed is None:
            return None
        fields = tuple((path, field) for axis in indexed[0].values() for path, field in sorted(axis.items()))
        if (not any(path.startswith(('/Pads[1]/', '/Shapes[1]/', '/Holes[1]/')) for path, _ in fields)
                or any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit
                       for _, field in fields)):
            return None
        return tuple((path, decimal_scale(field.values[0], 6).to_integral_value(rounding=ROUND_HALF_EVEN))
                     for path, field in fields)

    first, last = map(repeated, (earlier, saved))
    matched = set()
    for name in first.keys() & last.keys():
        old, new = first[name], last[name]
        if old.keys() != new.keys():
            continue
        keys = {path: anchors(pattern) for path, pattern in old.items()}
        if None not in keys.values() and len(set(keys.values())) == len(keys):
            if keys == {path: anchors(pattern) for path, pattern in new.items()}:
                matched.update(keys)
    return matched


def _pcb_xml_frame_translation(before, after):
    originals = tuple(_footprint_xml_positions(node, '') for node in (before, after))
    if any(item is None for item in originals):
        return None
    old, new = (item[0] for item in originals)
    coordinates = []
    translated = False
    for axis in ('X', 'Y'):
        previous, current = ({key: value for key, value in side[axis].items() if not key.startswith('/Model3D[')}
                             for side in (old, new))
        origin = '/Origin'+axis
        if previous.keys() != current.keys() or origin not in previous:
            return None
        if any(node is None or node.arguments[0].kind != 'number' or node.arguments[0].unit
               for fields in (previous, current) for node in fields.values()):
            return None
        a, b = (float(fields[origin].values[0]) for fields in (previous, current))
        for path, first in previous.items():
            last = current[path]
            x, y = float(first.values[0]), float(last.values[0])
            if first.path != last.path or not all(math.isfinite(value) for value in (a, b, x, y)):
                return None
            # Each token rounds independently after the local translation and
            # conversion to display units. Bound the four serialized operands.
            error = math.fsum(map(math.ulp, (a, b, x, y)))
            if abs(math.fsum((y, -x, a, -b))) > error:
                return None
            translated |= path != origin and abs(y-x) > error
            coordinates.append((path, first.path))

    return coordinates, translated


def _pcb_xml_placed_anchor_fields(component):
    fields = {'/X': _xml_attribute(component, 'X'), '/Y': _xml_attribute(component, 'Y')}

    def fixed(row, path):
        if _xml_key(row, 'Align') == 'Position':
            for axis in ('X', 'Y'):
                fields[path+axis] = _xml_attribute(row, axis)

    for name in ('RefDes', 'Name', 'Value', 'Pattern', 'Manufacturer', 'Datasheet'):
        for side in ('Silk', 'Assy'):
            marking = component.select(f'{name}Marking/{side}')
            if len(marking) == 1:
                fixed(marking[0], f'/{name}_{side}')
    for i, field in enumerate(component.select('AddFields/AddField'), 1):
        for side in ('Silk', 'Assy'):
            marking = field.select(side)
            if len(marking) == 1:
                fixed(marking[0], f'/UserFields[1]/UserField[{i}]/{side}')
    return fields


def _pcb_rotation(angle):
    """Evaluate the board rotation in the saved coordinate frame."""
    principal = math.remainder(angle, math.tau)
    if principal == 0:
        return 1., 0.
    if abs(principal) == math.pi / 2:
        return 0., math.copysign(1., principal)
    if abs(principal) == math.pi:
        return -1., 0.
    return math.cos(principal), math.sin(principal)


def _pcb_markings_rotate(placement):
    return placement.parent.parent.get('CompRotate', False)


def _same_pcb_world_anchor(old_position, new_position, old_point, new_point, rotation):
    ax, ay = old_point
    bx, by = new_point
    px, py = old_position
    qx, qy = new_position
    values = (ax, ay, bx, by, px, py, qx, qy)
    if any(not isinstance(value, (int, float)) or not math.isfinite(value) for value in values):
        return False
    cosine, sine = rotation
    dx, dy = math.fsum((bx, -ax)), math.fsum((by, -ay))
    # PCB placement angles rotate clockwise in shared coordinates.
    offsets = (math.fsum((qx, -px, cosine*dx, sine*dy)), math.fsum((qy, -py, -sine*dx, cosine*dy)))
    error = math.fsum(map(math.ulp, (*values, dx, dy)))
    return all(abs(value) <= error for value in offsets)


def _pcb_placement_world_anchors(old, new, fields):
    """Check every local anchor in board coordinates after XML import."""
    angle = old.get('Angle')
    if angle is None or angle != new.get('Angle'):
        return False
    rotation = _pcb_rotation(angle)
    position = tuple(tuple(doc.get(axis) for axis in 'XY') for doc in (old, new))
    fields = set(fields) - {'/X', '/Y'}
    for x_path in fields:
        start, field = x_path.rsplit('/', 1)
        if 'X' not in field:
            continue
        y_path = start+'/'+field.replace('X', 'Y', 1)
        if y_path not in fields:
            return False
        local = []
        for placement in (old, new):
            matches = placement.select(start.lstrip('/')) if start else [placement]
            if len(matches) != 1:
                return False
            local.append(tuple(matches[0].get(path.rsplit('/', 1)[1]) for path in (x_path, y_path)))
        axes = rotation
        if field.endswith(('SilkX', 'AssyX')):
            if _pcb_markings_rotate(old) != _pcb_markings_rotate(new):
                return False
            if not _pcb_markings_rotate(old):
                axes = (1., 0.)
        if not _same_pcb_world_anchor(*position, *local, axes):
            return False
    return True


def _pcb_xml_frame_extents(first, last, places):
    """Find declarations that could match the same derived print size."""
    extents = {}
    for axis in ('Width', 'Height'):
        a, b = (_xml_attribute(row, axis) for row in (first, last))
        if (a is None or b is None or a.path != b.path
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit
                       or not 0 < float(row.values[0]) < math.inf for row in (a, b))):
            continue
        if a.values == b.values:
            extents[axis] = None, a.path, False
        elif places is not None:
            previous, current = (_rounded_extent(row.values[0], places) for row in (a, b))
            if previous == current and previous > 0:
                extents[axis] = previous, a.path, True
    return extents


def _pcb_xml_measured_frame_extent(old, new, axes, places, units, printed, origins):
    if not axes:
        return True
    patterns = tuple(row.one('Pattern') for row in (old, new))
    try:
        bounds = tuple(pattern_bounds(pattern) for pattern in patterns)
    except ValueError:
        return False
    if any(body is None for body in bounds):
        return False
    scale = LengthUnits(units)
    for axis in axes:
        coordinate, edges = ('X', ('left', 'right')) if axis == 'Width' else ('Y', ('top', 'bottom'))
        spans = []
        resolutions = []
        sizes = []
        for owner, pattern, body, origin in zip((old, new), patterns, bounds, origins, strict=True):
            span, size = getattr(body, axis.lower()), pattern.get(axis)
            limits = tuple(getattr(body, edge) for edge in edges)
            # XML Y is inverted, and a bottom placement also mirrors X.
            sign = -1 if coordinate == 'Y' or owner['BottomSide'] else 1
            offset = sign*scale.to_shared(_xml_key(origin, coordinate)) - pattern['Origin'+coordinate]
            uncentered = tuple(edge+offset for edge in limits)
            if size is None or min(span, size) <= 0 or not all(math.isfinite(value)
                    for value in (span, size, *limits, *uncentered)):
                return False
            # The reader measures before centering. Each frame rounds the two
            # endpoints and their difference at the resolution of its operands.
            resolution = math.fsum(map(math.ulp, (*limits, span)))
            if abs(size-span) > resolution + math.fsum(map(math.ulp, (*uncentered, size))):
                return False
            spans.append(span)
            sizes.append(size)
            resolutions.append(resolution)
        measured, reused = spans
        declared, _, declaration_changed = printed[axis]
        if abs(measured-reused) > math.fsum(resolutions):
            return False
        # A declaration carried unchanged from a previous save can be
        # rounded more coarsely than the body the reader measures.
        if declaration_changed and any(_rounded_extent(scale.from_shared(value), places) != declared
                                       for value in (measured, reused, *sizes)):
            return False
    return True


def pcb_xml_equivalent_frames(before, after, baseline, actual, changes):
    """Check a uniform change of template origin and its placed board anchors."""
    profile, units = _same_pcb_xml_placement_units(before, after)
    if units is None or not hasattr(baseline, 'select'):
        return {}, {}
    left, right = changes
    by_placement = defaultdict(set)
    for path in left.keys() | right.keys():
        if (owner := _PCB_PLACED_OWNER.match(path)) is not None:
            by_placement[owner[0]].add(path)
    model = {}
    syntax = {}
    rule = 'pcb-xml-placement-frame'
    extent_rule = 'pcb-xml-redundant-placement-extent'
    places = _pcb_xml_placement_extent_places(profile, units)
    for first, last, owners in _pcb_xml_placed_pattern_pairs(before, after):
        extents = _pcb_xml_frame_extents(first, last, places)
        extent_changes = {axis for axis, item in extents.items() if item[2]}
        old_origin, new_origin = first.child('Origin'), last.child('Origin')
        if old_origin is None or new_origin is None:
            continue
        if not extent_changes and all(_xml_key(old_origin, axis) == _xml_key(new_origin, axis) for axis in 'XY'):
            continue
        translation = _pcb_xml_frame_translation(first, last)
        if translation is None:
            continue
        coordinates, translated = translation
        if not translated and not extent_changes:
            continue
        wire = {key for _, key in coordinates}
        extent_wire = {extents[axis][1] for axis in extent_changes}
        if _xml_contents(first, omit_paths=wire|extent_wire) != _xml_contents(last, omit_paths=wire|extent_wire):
            continue
        checked = {}
        for a, b in owners:
            old_fields, new_fields = (_pcb_xml_placed_anchor_fields(row) for row in (a, b))
            if old_fields.keys() != new_fields.keys() or any(
                    x is None or y is None or x.path != y.path
                    for x, y in ((old_fields[key], new_fields[key]) for key in old_fields)):
                break
            omit = {node.path for node in old_fields.values()}
            if _xml_contents(a, omit_paths=omit) != _xml_contents(b, omit_paths=omit):
                break
            owner = a.path.removeprefix('/Source[1]')
            old, new = (doc.select(owner) for doc in (baseline, actual))
            if len(old) != 1 or len(new) != 1 or any(
                    row.get('RefDes') != a.scalar('RefDes') for row in (old[0], new[0])):
                break
            fields = {*old_fields, *('/Pattern[1]'+key for key, _ in coordinates)}
            paths = {owner+key for key in fields}
            differences = by_placement[owner]
            extent_paths = {owner+'/Pattern[1]/'+axis: axis for axis in extents}
            changed_sizes = differences & extent_paths.keys()
            axes = extent_changes | {extent_paths[path] for path in changed_sizes}
            if (differences - paths - changed_sizes or not _pcb_placement_world_anchors(old[0], new[0], fields)
                    or not _pcb_xml_measured_frame_extent(old[0], new[0], axes, places, units, extents, (old_origin, new_origin))):
                break
            checked.update(dict.fromkeys(differences - changed_sizes, rule))
            checked.update(dict.fromkeys(changed_sizes, extent_rule))
            wire.update(omit)
        else:
            model.update(checked)
            syntax.update(dict.fromkeys((path+'/@0' for path in wire), rule))
            syntax.update(dict.fromkeys((path+'/@0' for path in extent_wire), extent_rule))
    return model, syntax


def pcb_xml_repeated_placement_units(before, after, baseline, actual, changes):
    """Verify coordinates printed from the first reopened footprint and decoded directly."""
    _, display = _same_pcb_xml_placement_units(before, after)
    if display is None:
        return {}, {}
    units = LengthUnits(display)
    left, right = changes
    by_placement = defaultdict(dict)
    for path in left.keys() | right.keys():
        if owner := _PCB_PLACED_OWNER.match(path):
            by_placement[owner[0]][path.removeprefix(owner[0]+'/Pattern[1]')] = path
    model, syntax = {}, {}
    rule = 'pcb-xml-repeated-placement-units'
    extent_rule = 'pcb-xml-redundant-placement-extent'
    reprinted_extent = 'pcb-xml-reprinted-measured-placement-extent'
    for earlier, saved, owners in _pcb_xml_placed_pattern_pairs(before, after):
        owners = [(a, b, a.path.removeprefix('/Source[1]')) for a, b in owners]
        positions = [_footprint_xml_positions(row, '') for row in (earlier, saved)]
        if any(position is None for position in positions):
            continue
        former, current = ({key: (axis, token) for axis, fields in position[0].items() for key, token in fields.items()
                            if token is not None and not key.startswith('/Model3D[')} for position in positions)
        if former.keys() != current.keys() or any(former[key][1].path != token.path for key, (_, token) in current.items()):
            continue
        changed_tokens = {key for key, (_, token) in current.items() if token.values != former[key][1].values}
        extents = {}
        for axis in ('Width', 'Height'):
            a, b = (_xml_attribute(row, axis) for row in (earlier, saved))
            if (a is not None and b is not None and a.path == b.path and a.values != b.values
                    and all(token.arguments[0].kind == 'number' and not token.arguments[0].unit
                            and 0 < float(token.values[0]) < math.inf for token in (a, b))):
                extents['/'+axis] = a, b
        if not (changed_tokens or extents or any(path in by_placement for _, _, path in owners)):
            continue
        coordinates = {token.path for _, token in former.values()}
        if (_xml_contents(earlier, omit=('Width', 'Height'), omit_paths=coordinates)
                != _xml_contents(saved, omit=('Width', 'Height'), omit_paths=coordinates)):
            continue
        anchors = {'/Pattern[1]'+key for key in current}
        origins = earlier.child('Origin'), saved.child('Origin')
        proved_wire = None
        for a, b, owner in owners:
            changed = by_placement.get(owner, {})
            if (changed.keys() - current.keys() - {'/Width', '/Height'}
                    or _xml_contents(a) != _xml_contents(b)):
                break
            placed = [document.select(owner) for document in (baseline, actual)]
            if any(len(rows) != 1 for rows in placed):
                break
            old, new = (rows[0] for rows in placed)
            if (old['RefDes'] != a.scalar('RefDes') or old['RefDes'] != new['RefDes']
                    or any(old[field] != new[field] for field in ('X', 'Y', 'Angle', 'BottomSide'))
                    or not _pcb_placement_world_anchors(old, new, anchors)):
                break
            old_pattern, new_pattern = old.one('Pattern'), new.one('Pattern')
            verified_wire = {}
            for key in changed_tokens | (changed.keys() & current.keys()):
                axis, token = current[key]
                sign = -1 if axis == 'Y' or old['BottomSide'] else 1
                parent, field = key.rsplit('/', 1)
                first, last = ((pattern.one(parent.lstrip('/')) if parent else pattern)[field]
                               for pattern in (old_pattern, new_pattern))
                if (not _exact_xml_length(token, first, last, units, sign)
                        or math.nextafter(first, last) != last):
                    continue
                if key in changed:
                    model[changed[key]] = rule
                verified_wire[token.path+'/@0'] = rule
            for key in (changed.keys() & {'/Width', '/Height'}) | extents.keys():
                axis = key[1:]
                before_size, after_size = old_pattern[axis], new_pattern[axis]
                token = _xml_attribute(saved, axis)
                if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                        or not any(_number_equals(token.values[0], units.from_shared(size))
                                   for size in (before_size, after_size))
                        or math.nextafter(before_size, after_size) != after_size):
                    continue
                try:
                    bounds = pattern_bounds(new_pattern)
                except ValueError:
                    continue
                if bounds is not None and getattr(bounds, axis.lower()) == after_size:
                    if key in changed:
                        model[changed[key]] = extent_rule
                    if key not in extents:
                        continue
                    prior, _ = extents[key]
                    if _within_extent_roundoff(prior.values[0], token.values[0]):
                        verified_wire[token.path+'/@0'] = extent_rule
                    elif 0 <= old_pattern['Type'] < 14:
                        coordinate = 'X' if axis == 'Width' else 'Y'
                        if all(origin is not None and type(_xml_key(origin, coordinate)) in (int, float, Decimal)
                               for origin in origins) and _pcb_xml_measured_frame_extent(
                                old, new, {axis}, None, display, {axis: (None, token.path, False)}, origins):
                            verified_wire[token.path+'/@0'] = reprinted_extent
            proved_wire = (verified_wire if proved_wire is None else
                           {path: value for path, value in verified_wire.items() if proved_wire.get(path) == value})
        else:
            syntax.update(proved_wire or {})
    return model, syntax


def _xml_print_axis_deltas(earlier, written, grid=_XML_INCH_GRID):
    canonical, generated = ({p: Fraction(str(node.values[0])) for p, node in fields.items()}
                            for fields in (earlier, written))
    if any((value / grid).denominator != 1 for value in canonical.values()):
        return None
    return {p: value - generated[p] for p, value in canonical.items()}


def _xml_saved_axis_shift(earlier, written, anchor):
    distances = _xml_print_axis_deltas(earlier, written)
    if distances is None:
        return False
    half = _XML_INCH_GRID / 2
    # The origin and geometry must independently show the shift.
    return (abs(distances[anchor]) > half and any(p != anchor and abs(delta) > half for p, delta in distances.items())
            and max(distances.values()) - min(distances.values()) < _XML_INCH_GRID)


def _xml_centered_print_matches(earlier, written, anchor, ipc, candidates, grid=_XML_INCH_GRID):
    distances = _xml_print_axis_deltas(earlier, written, grid)
    if distances is None:
        return set()
    # Each coordinate constrains the translation to within half a print tick
    # of its measured delta. Keep the two tightest bounds so that a position,
    # including coincident vertices, cannot supply its own proof.
    limits = {}
    for path, distance in distances.items():
        if path == ipc:
            continue
        coordinate = None if path == anchor else written[path].values[0]
        lower, upper = limits.get(coordinate, (distance, distance))
        limits[coordinate] = max(lower, distance), min(upper, distance)
    if len(limits) < 2:
        return set()
    lowers = nlargest(2, limits, key=lambda p: limits[p][0])
    uppers = nsmallest(2, limits, key=lambda p: limits[p][1])
    half = grid / 2
    highest, lowest = limits[lowers[0]][0], limits[uppers[0]][1]
    # When every geometry coordinate is a nearest print at zero translation,
    # an exact midpoint admits either adjacent grid value. The arithmetic
    # above uses the raw decimals, so nearby coordinates cannot pass as ties.
    verified = set()
    if -half <= lowest <= highest <= half:
        verified.update(p for p in candidates if p != ipc and abs(distances[p]) == half)
    if highest - lowest >= grid:
        return verified
    for path in candidates - verified:
        if path == ipc:
            lower, upper = lowers[0], uppers[0]
        else:
            if len(limits) < 3:
                continue
            coordinate = written[path].values[0]
            lower = lowers[1] if coordinate == lowers[0] else lowers[0]
            upper = uppers[1] if coordinate == uppers[0] else uppers[0]
        first, last = limits[lower][0] - half, limits[upper][1] + half
        distance = distances[path]
        if distance - half <= first < last <= distance + half:
            verified.add(path)
    return verified


def _xml_shared_print_midpoints(earlier, written, anchor, ipc, authored, units):
    """Verify each midpoint from its preserved input and serialized coordinate."""
    distances = _xml_print_axis_deltas(earlier, written)
    if distances is None:
        return set()
    half = _XML_INCH_GRID / 2
    scale = Fraction(str(units.to_shared(1)))
    verified = set()
    for path, distance in distances.items():
        if path == ipc or abs(distance) < half:
            continue
        if path != anchor and path in authored:
            edge = Fraction(str(earlier[path].values[0]))
            midpoint = edge - (half if distance > 0 else -half)
            known = authored[path]
            # The measure can lie exactly on the grid in the written units,
            # or be the float of the midpoint in shared units. Converting
            # an already rounded inch float can land on another adjacent float.
            if ((abs(distance) == half or known in (float(midpoint*scale), units.to_shared(float(midpoint))))
                    and _number_equals(written[path].values[0], units.from_shared(known))
                    and all(units.to_shared(float(endpoint)) != known for endpoint in (edge, 2*midpoint-edge))):
                verified.add(path)
    return verified


def _xml_legacy_drawing_frame(older, written, anchor, authored, authored_origin, frame, units, sign):
    size, origin, center = frame
    scale = Fraction(str(units.to_shared(1)))
    half = _XML_INCH_GRID / 2

    def printed(node, raw):
        value = Fraction(str(node.values[0]))
        return (value / _XML_INCH_GRID).denominator == 1 and abs(value - sign*raw/scale) <= half

    if size <= 0 or origin - center != authored_origin or not printed(older[anchor], Fraction(str(origin))):
        return set()
    extent = Fraction(str(size))
    verified = set()
    for path, coordinate in authored.items():
        # A legacy drawing control is a four-place fraction of the saved
        # extent. Undo centering, then require a unique binary grid value
        # that reproduces the authored float through the native operations.
        n = round((coordinate + center) / size * 10_000)

        def loaded(ticks):
            return (ticks / 10_000) * size - center

        if (loaded(n) != coordinate or coordinate in (loaded(n-1), loaded(n+1))
                or not _number_equals(written[path].values[0], sign*units.from_shared(coordinate))):
            continue
        if printed(older[path], Fraction(n, 10_000)*extent):
            verified.add(path)
    return verified


def _xml_written_footprint_center(source, path, axis, fields, units, sign, *, attached):
    """Return the measured source center if every written position agrees."""
    if source is None:
        return None
    try:
        footprint = source.one(path)
        body = _diptrace_native._standalone_xml_footprint_bounds(footprint, attached=attached)
        if body is None:
            return None
        center = body.center[axis == 'Y']
        for field, node in fields.items():
            record, name = field[len(path):].rsplit('/', 1)
            member = footprint.one(record[1:]) if record else footprint
            value = member.get(name)
            if type(value) not in (int, float) or not _number_equals(node.values[0], sign*units.from_shared(value-center)):
                return None
    except (LookupError, ValueError):
        return None
    return center


def _xml_legacy_binary_axis(earlier, written, anchor, authored_origin, frame, written_center, units, sign):
    """Check one complete axis against the native source frame before it was centered."""
    size, origin, center = frame
    if (size <= 0 or not center or origin-center != authored_origin
            or len({node.values[0] for field, node in written.items() if field != anchor}) < 2):
        return False
    distances = _xml_print_axis_deltas(earlier, written)
    if distances is None:
        return False
    half = _XML_INCH_GRID / 2
    scale = Fraction(str(units.to_shared(1)))
    old_origin = Fraction(str(earlier[anchor].values[0]))
    shift = sign*(Fraction(str(center)) + Fraction(str(written_center))) / scale
    return (abs(old_origin - sign*Fraction(str(origin))/scale) <= half
            and all(abs(distance - shift) <= half for distance in distances.values()))


def _xml_frame_model_settings_agree(before, after, owner, units, left, right, input_delta):
    placement = ('IPC_XOff', 'IPC_YOff', 'AutoHeight')
    if _xml_contents(before, placement) == _xml_contents(after, placement):
        return True
    offsets = before.children('Offset'), after.children('Offset')
    if any(len(rows) != 1 for rows in offsets):
        return False
    (old,), (new,) = offsets
    ignored_before, ignored_after = set(), set()
    for axis, sign in (('X', 1), ('Y', -1), ('Z', 1)):
        original, written = (_xml_attribute(row, axis) for row in (old, new))
        if original is None or written is None or original.values == written.values:
            continue
        if reference_xml_retained_length(old, new, axis, sign, owner+'/Offset[1]', units, 6,
                                         left, right, input_delta) is None:
            return False
        ignored_before.add(original.path)
        ignored_after.add(written.path)
    return (_xml_contents(before, placement, omit_paths=ignored_before)
            == _xml_contents(after, placement, omit_paths=ignored_after))


def _xml_footprint_frame_projections(path, old, new, left, right, input_delta, origins, units, *,
                                     match_centered_ipc, allow_zero_ipc=False, legacy_frames=None, source_model=None,
                                     attached=False, normalized_vertices=True):
    """Account for translation in the serialized frame and recentering on read."""
    raw_origins = tuple(row.child('Origin') for row in (old, new))
    if any(row is None for row in raw_origins):
        return {}, {}, set()
    half = _XML_INCH_GRID / 2
    shifted_axes, centered_axes = set(), set()
    for axis in ('X', 'Y'):
        a, b = (_xml_attribute(row, axis) for row in raw_origins)
        if any(node is None or node.arguments[0].kind != 'number' or node.arguments[0].unit for node in (a, b)):
            continue
        if abs(Fraction(str(a.values[0])) - Fraction(str(b.values[0]))) > half:
            shifted_axes.add(axis)
        elif origins is not None and (a.values == b.values or _xml_measured_rounding(a, b, 6, include_zero=True)):
            centered_axes.add(axis)
    if not shifted_axes and not centered_axes:
        return {}, {}, set()

    first, last = (_footprint_xml_positions(row, path) for row in (old, new))
    if first is None or last is None:
        return {}, {}, set()
    earlier, identity = first
    written, new_identity = last
    source, output = input_delta
    if (identity != new_identity or any(left.get(p) != right.get(p) or source.get(p) != output.get(p)
                                       for p in identity)):
        return {}, {}, set()
    model, syntax, matched = {}, {}, set()
    length = ('number', 'shared length')
    for axis in sorted(shifted_axes | centered_axes):
        legacy = set()
        binary_frame = set()
        sign = 1 if axis == 'X' else -1
        a, b = earlier[axis], written[axis]
        if a.keys() != b.keys():
            continue
        if any(node is None or node.arguments[0].kind != 'number' or node.arguments[0].unit for fields in (a, b)
               for node in fields.values()):
            continue
        ipc = path + '/Model3D[1]/IPC_' + axis + 'Off'
        anchor = path+'/Origin'+axis
        # Import centers the decoded footprint once more. Even a saved
        # centered frame can move by a final floating-point step on read.
        center = sign*units.to_shared(b[anchor].values[0]) - origins[axis][1] if origins is not None else 0.
        written_frame_verified = None

        def matches_written_frame():
            nonlocal written_frame_verified
            if written_frame_verified is None:
                written_frame_verified = _xml_written_footprint_center(
                    source_model, path, axis, b, units, sign, attached=attached) is not None
            return written_frame_verified

        def retained(p):
            actual = right.get(p, output.get(p))
            authored = source.get(p, None if p in output else actual)
            if authored == actual:
                return True
            value = b[p].values[0]
            if (authored is None or actual is None or authored[:2] != length or actual[:2] != length
                    or actual[2] != sign*units.to_shared(value) - center):
                return False
            if _number_equals(value, sign*units.from_shared(authored[2])):
                return True
            return axis in centered_axes and matches_written_frame()

        changed = {p for p in a if left.get(p) != right.get(p)}
        if axis in shifted_axes:
            positions = a.keys()
            if not _xml_saved_axis_shift(a, b, anchor):
                # Legacy Component XML can leave a zero 3D offset in the
                # saved frame of a translated footprint. Check the physical
                # geometry independently and keep the 3D result in review.
                if (not attached or legacy_frames is None or ipc not in positions
                        or a[ipc].values != (0,) or b[ipc].values != (0,)
                        or not matches_written_frame() or path not in legacy_frames()):
                    continue
                positions = positions - {ipc}
                first, last = ({p: fields[p] for p in positions} for fields in (a, b))
                if not _xml_saved_axis_shift(first, last, anchor):
                    continue
                changed.intersection_update(positions)
            if not all(retained(p) for p in positions) and not matches_written_frame():
                continue
            rule = _LIBRARY_XML_SAVED_FRAME
        else:
            changed = {p for p in changed if (match_centered_ipc or p != ipc) and retained(p)}
            rounded = {p for p in changed if a[p].values == b[p].values
                       or _xml_measured_rounding(a[p], b[p], 6, include_zero=p == anchor or (p == ipc and allow_zero_ipc))}
            candidates = changed - rounded - {anchor}
            midpoints, printed_frame = set(), set()
            if candidates and all(retained(p) for p in a if p != ipc):
                printed_frame = _xml_centered_print_matches(a, b, anchor, ipc, candidates)
                rounded.update(printed_frame)
                authored = {p: sign*fact[2] for p in candidates
                            if (fact := source.get(p, None if p in output else right.get(p))) is not None
                            and fact[:2] == length}
                midpoints = _xml_shared_print_midpoints(a, b, anchor, ipc, authored, units)
                rounded.update(midpoints)
                if (normalized_vertices and legacy_frames is not None and candidates - rounded
                        and (frame := legacy_frames().get(path)) is not None):
                    # Lines and filled rectangles in older component footprints
                    # retain their normalized controls through the saved frame.
                    types = ('Line', 'FillRect') if attached else ('Line', 'Obround', 'FillRect', 'Arc', 'Polygon')
                    resampled = set(frame[2])
                    drawings = {path+f'/Shapes[1]/Shape[{i}]' for i, shape in
                                enumerate(_xml_records(old, 'Shapes', 'Shape'), 1)
                                if i not in resampled and _xml_key(shape, 'Type') in types}
                    points = {p: sign*authored[p] for p in candidates - rounded if p in authored
                              and p.rsplit('/Points_New[1]/', 1)[0] in drawings}
                    anchor_fact = source.get(anchor, None if anchor in output else (*length, origins[axis][1]))
                    if points and anchor_fact is not None and anchor_fact[:2] == length:
                        legacy = _xml_legacy_drawing_frame(a, b, anchor, points, anchor_fact[2],
                                                           frame[axis == 'Y'], units, sign)
                        rounded.update(legacy)
            changed = rounded
            positions = legacy | midpoints | {
                p for p in changed if any(side.get(p, (None, '', None))[2] != sign*units.to_shared(fields[p].values[0])
                                          for side, fields in zip((left, right), (a, b)))
            }
            # Pattern Editor can shift the frame within one print step even
            # when neither XML reader has to recenter the decoded coordinates.
            printed_only = {p for p in printed_frame - positions - {ipc}
                            if not _xml_measured_rounding(a[p], b[p], 6, include_zero=True)}
            if not attached and printed_only and matches_written_frame():
                positions.update(printed_only)
            if attached and legacy_frames is not None:
                pending = {p for p in a.keys() - positions - {anchor, ipc} if a[p].values != b[p].values}
                pending_ipc = ipc in candidates and ipc not in positions
                if ((pending or pending_ipc) and (frame := legacy_frames().get(path)) is not None and not frame[2]
                        and frame[axis == 'Y'][2]):
                    first, last = ({p: node for p, node in fields.items() if p != ipc} for fields in (a, b))
                    writer_center = _xml_written_footprint_center(source_model, path, axis, last, units, sign,
                                                                 attached=attached)
                    anchor_fact = source.get(anchor, None if anchor in output else (*length, origins[axis][1]))
                    if (writer_center is not None and anchor_fact is not None and anchor_fact[:2] == length
                            and _xml_legacy_binary_axis(first, last, anchor, anchor_fact[2], frame[axis == 'Y'],
                                                        writer_center, units, sign)):
                        binary_frame = pending
                        # The physical anchors establish the frame independently.
                        # Verify the IPC token against that same measured shift.
                        if (pending_ipc and _xml_frame_model_settings_agree(
                                a[ipc].parent, b[ipc].parent, path+'/Model3D[1]', units, left, right, input_delta)
                                and _xml_written_footprint_center(source_model, path, axis, {ipc: b[ipc]}, units, sign,
                                                                  attached=attached) == writer_center
                                and _xml_legacy_binary_axis(a, b, anchor, anchor_fact[2], frame[axis == 'Y'],
                                                            writer_center, units, sign)):
                            binary_frame.add(ipc)
                        positions.update(binary_frame)
                        changed.update(p for p in binary_frame if left.get(p) != right.get(p))
            if not positions or not (binary_frame or any(p != anchor for p in changed)):
                continue
            rule = _LIBRARY_XML_CENTERED_FRAME
        if changed:
            if origins is None or any(side.get(p, ())[:2] != length for side in (left, right) for p in changed):
                continue
            if not all(shared_decode_shift({p: sign*units.to_shared(fields[p].values[0]) for p in (*changed, anchor)},
                                           {**{p: side[p][2] for p in changed}, anchor: origin})
                       for fields, side, origin in zip((a, b), (left, right), origins[axis])):
                continue
        matched.update(positions)
        model.update(dict.fromkeys(changed & positions, rule))
        model.update(dict.fromkeys(legacy, _LIBRARY_XML_LEGACY_DRAWING_FRAME))
        model.update(dict.fromkeys(changed & binary_frame, _LIBRARY_XML_LEGACY_BINARY_FRAME))
        for p in positions:
            before, after = a[p], b[p]
            if before.values != after.values:
                key = _xml_wire_pair(before.path+'/@0', after.path+'/@0')
                syntax[key] = model.get(p, _LIBRARY_XML_LEGACY_BINARY_FRAME if p in binary_frame else rule)
    return model, syntax, matched


def _terminal_contour_changes(left, right):
    tables = defaultdict(set)
    for path in left.keys() | right.keys():
        if (match := _TERMINAL_CONTOUR.match(path)) is not None and left.get(path) != right.get(path):
            tables[match['table']].add(path)
    return tables


def _xml_contour_vertices(owner):
    points = owner.child('Points')
    if points is None:
        return ()
    vertices = []
    if points.arguments:
        return None
    for row in points.children():
        axes = tuple(_xml_attribute(row, axis) for axis in ('X', 'Y'))
        if (row.kind not in ('Point', 'Item') or row.arguments or len(row.children()) != 2
                or any(axis is None or axis.arguments[0].kind != 'number' or axis.arguments[0].unit for axis in axes)):
            return None
        vertices.append(axes)
    return tuple(vertices)


def _xml_contour_facts(table, vertices, units, x_sign):
    facts, measurements = {}, {}
    if vertices:
        facts[table+'/@record'] = ('record', '', 'Points')
    for index, pair in enumerate(vertices, 1):
        point = f'{table}/pt[{index}]'
        facts[point+'/@record'] = ('record', '', 'Point')
        for axis, entry, sign in zip(('X', 'Y'), pair, (x_sign, -1)):
            key = point+'/'+axis
            measured = entry.values[0]
            facts[key] = ('number', 'shared length', sign * units.to_shared(measured))
            measurements[key] = (measured, sign)
    return facts, measurements


def _xml_circular_terminal(row):
    width, height = (_xml_attribute(row, key) for key in ('Width', 'Height'))
    return (all(field is not None and field.arguments[0].kind == 'number' and not field.arguments[0].unit
                for field in (width, height))
            and width.values[0] == height.values[0] > 0)


def _shared_terminal_contours(uses, changes, left, right, input_delta, units):
    """Verify that a shared terminal style carries one of its authored inactive contours."""
    if not uses:
        return {}, {}
    source, output = input_delta
    input_changes = _terminal_contour_changes(source, output)
    model, syntax = {}, {}
    for (_, rule), group in uses.items():
        if len(group) < 2 or not any(table in changes for table, *_ in group):
            continue
        verified = []
        witnesses = set()
        for table, old, new, x_sign, same_geometry in group:
            original, generated = (_xml_contour_vertices(row) for row in (old, new))
            if original is None or generated is None:
                continue
            actual, values = _xml_contour_facts(table, generated, units, x_sign)
            for path in input_changes.get(table, ()):
                saved, authored = output.get(path), source.get(path)
                if (path not in values or authored is None or authored[:2] != ('number', 'shared length')
                        or saved != actual[path]):
                    break
                displayed, sign = values[path]
                if not _number_equals(displayed, sign*units.from_shared(authored[2])):
                    break
            else:
                # The canonical shared style must match another use's retained contour.
                same_contour = len(original) == len(generated) and all(
                    a.values == b.values or _xml_measured_rounding(a, b, 6)
                    for former, kept in zip(original, generated) for a, b in zip(former, kept))
                if same_contour and same_geometry:
                    witnesses.add(table)
                verified.append((table, old, new, x_sign, original, actual, same_contour))
        if not witnesses:
            continue
        for table, old, new, x_sign, original, actual, same_contour in verified:
            if same_contour or table not in changes or not witnesses - {table}:
                continue
            expected, _ = _xml_contour_facts(table, original, units, x_sign)
            paths = changes[table]
            body = {p for p in expected.keys() | actual.keys() if expected.get(p) != actual.get(p)}
            # An empty collection may already exist in both loaded models.
            if paths != (body if table+'/@record' in paths else body - {table+'/@record'}):
                continue
            if any(left.get(p) != expected.get(p) or right.get(p) != actual.get(p) for p in paths):
                continue
            model.update(dict.fromkeys(paths, rule))
            terminal_syntax = {}
            for terminal in (old, new):
                points = terminal.child('Points')
                if points is not None:
                    terminal_syntax.update((new.path + path[len(terminal.path):], rule)
                                           for path in _xml_subtree_rules(points, rule))
            dimensions = ('X', 'Y', 'Width', 'Height')
            if (_xml_contents(old, dimensions, omit_elements=('Points',))
                    == _xml_contents(new, dimensions, omit_elements=('Points',))):
                terminal_syntax[new.path+'/@content'] = rule
            syntax.update(_xml_relative_style_rules(old, new, terminal_syntax))
    return model, syntax


def _round_terminal_outline(old, new, owner, paths, left, right, source_model, units):
    """Check a legacy round terminal's empty or two-zero-vertex outline."""
    rows = (old, new)
    if any(_xml_key(row, 'Shape') != 'Obround'
           or any(_xml_key(row, key) != 0 for key in ('X', 'Y', 'Angle'))
           or _xml_key(row, 'Corner') not in (0, None) for row in rows):
        return {}
    vertices = tuple(_xml_contour_vertices(row) for row in rows)
    if any(outline is None for outline in vertices) or sorted(map(len, vertices)) != [0, 2]:
        return {}
    if any(token.values[0] != 0 for outline in vertices for point in outline for token in point):
        return {}
    try:
        authored = source_model.one(owner.rstrip('/'))
    except (ValueError, KeyError):
        return {}
    diameter = authored.get('ShapeWidth')
    if (authored.get('Type') != 1 or not diameter or diameter <= 0 or authored.get('ShapeHeight') != diameter
            or any(authored.get(key) != 0 for key in ('X', 'Y', 'Angle', 'ShapeCorner'))):
        return {}
    original_points = [(point['X'], point['Y']) for point in authored.select('ShapePoints/pt')]
    if original_points != [(0, 0)] * len(vertices[1]):
        return {}
    for field in ('Width', 'Height'):
        tokens = tuple(_xml_attribute(row, field) for row in rows)
        if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in tokens):
            return {}
        printed, saved = (token.values[0] for token in tokens)
        if (not _number_equals(saved, units.from_shared(diameter))
                or not (printed == saved or _xml_measurement_prints_as(printed, saved, 6))):
            return {}
    table = owner+'ShapePoints[1]'
    expected, actual = (_xml_contour_facts(table, outline, units, 1)[0] for outline in vertices)
    keys = expected.keys() | actual.keys()
    changed = {path for path in keys if expected.get(path) != actual.get(path)}
    if table+'/@record' not in paths:
        changed.discard(table+'/@record')
    if paths != changed or any(left.get(p) != expected.get(p) or right.get(p) != actual.get(p) for p in paths):
        return {}
    points = rows[0 if vertices[0] else 1].child('Points')
    rule = ELIXML_ROUND_TERMINAL_OUTLINE
    syntax = {new.path + path[len(points.parent.path):]: rule for path in _xml_subtree_rules(points, rule)}
    if _xml_contents(old, omit_elements=('Points',))[2] == _xml_contents(new, omit_elements=('Points',))[2]:
        syntax[new.path+'/@content'] = rule
    return _xml_relative_style_rules(old, new, syntax)


def _retained_paste_segment_facts(segment, table, left, right, input_delta, units):
    """Verify the complete ordered list against its source and written coordinates."""
    source, output = input_delta
    prefix = table+'/pt['
    if any(path.startswith(prefix) for path in left):
        return ()
    coordinates = ('X1', 'Y1', 'X2', 'Y2')
    points = segment.children('Item')
    if not points or len(points) != len(segment.items):
        return ()
    length = ('number', 'shared length')
    facts = {}
    for index, row in enumerate(points, 1):
        owner = f'{prefix}{index}]/'
        facts[owner+'@record'] = ('record', '', 'PasteSegment')
        if len(row.items) != len(coordinates):
            return ()
        for field in coordinates:
            token = _xml_attribute(row, field)
            if token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit:
                return ()
            key = owner+field
            sign = -1 if field.startswith('Y') else 1
            actual = (*length, sign*units.to_shared(token.values[0]))
            authored = source.get(key, None if key in output else actual)
            if (authored is None or authored[:2] != length or output.get(key, actual) != actual
                    or not _number_equals(token.values[0], units.from_shared(sign*authored[2]))):
                return ()
            facts[key] = actual
    saved = {path: fact for path, fact in right.items() if path.startswith(prefix)}
    if facts != saved or any(path.startswith(prefix) and path not in facts for path in source.keys() | output.keys()):
        return ()
    if any(path.endswith('/@record') and path in output and source.get(path) != fact for path, fact in facts.items()):
        return ()
    return facts.keys()


def _verified_legacy_standalone_pad_frame(before, after, left, right, input_delta, *, frame_origins, source_model):
    """Use a proved footprint frame when older XML renumbers repeated pads."""
    format = before.metadata.get('source_format')
    if format not in ('libxml', 'elixml') or source_model is None or any(
            (tree.metadata.get('source_format'), tree.metadata.get('source_version'), tree.metadata.get('units'))
            != (format, '4.3.0.5', 'inch') for tree in (before, after)):
        return None
    scope = '/Library/Library' if format == 'elixml' else '/Library'
    if any(len(rows := tree.select(scope)) != 1 or _xml_key(rows[0], 'Units') != 'inch' for tree in (before, after)):
        return None
    units = LengthUnits('inch')
    frame_rules = {_LIBRARY_XML_SAVED_FRAME}
    if format == 'libxml':
        frame_rules.add(_LIBRARY_XML_CENTERED_FRAME)

    @cache
    def owner_indexes():
        indexes = []
        for tree in (before, after):
            owners = defaultdict(set)
            for path, pattern in _standalone_xml_patterns(tree).items():
                owners[pattern.path].add(path)
            indexes.append(owners)
        return indexes

    @cache
    def frame(old, new):
        earlier, saved = owner_indexes()
        owners = earlier.get(old.path)
        identity = _standalone_pattern_identity(old)
        if (not owners or owners != saved.get(new.path) or not identity[0]
                or identity != _standalone_pattern_identity(new) or _xml_key(old, 'Type') != _xml_key(new, 'Type')):
            return None
        proofs = []
        for owner in sorted(owners):
            _, wire, _ = _xml_footprint_frame_projections(owner, old, new, left, right, input_delta,
                                                         frame_origins.get(owner), units, match_centered_ipc=True,
                                                         source_model=source_model, attached=format == 'elixml')
            proofs.append({(path, rule) for path, rule in wire.items() if rule in frame_rules})
        return _verified_xml_pad_axis(format, (units, units), dict(set.intersection(*proofs)))

    def verify(old, new, old_origin, new_origin, axis):
        witness = frame(old_origin.parent, new_origin.parent)
        return witness is not None and witness(old, new, old_origin, new_origin, axis)

    return verify


def standalone_xml_inch_precision(before, after, left, right, input_delta, *, style_rules, pad_keys, frame_origins,
                                  positioned_groups, extent_bounds, native_input=False, legacy_frames=None,
                                  source_model=None, retained_secondary_prefixes=(), symbol_extents=None,
                                  normalized_vertices=True, pad_frame_axis=None):
    """Verify six-decimal inch exports against retained library geometry."""
    keys = ('source_format', 'source_version', 'units')
    version = before.metadata.get('source_version')
    format = before.metadata.get('source_format')
    if format not in ('libxml', 'elixml') or version not in _MEASURED_FOOTPRINT_XML_PROFILES:
        return {}, {}
    if any(tuple(tree.metadata.get(key) for key in keys) != (format, version, 'inch') for tree in (before, after)):
        return {}, {}
    scope = '/Library' if format == 'libxml' else '/Library/Library'
    for tree in (before, after):
        library = tree.select(scope)
        root = tree.select('/Library')
        if len(root) != 1 or _xml_key(root[0], 'Units') != 'inch':
            return {}, {}
        if library and (len(library) != 1 or _xml_key(library[0], 'Units') != 'inch'):
            return {}, {}

    rule = _STANDALONE_XML_INCH_PRECISION
    units = LengthUnits('inch')
    length = ('number', 'shared length')
    source, output = input_delta
    model, syntax = {}, {}
    extents = defaultdict(list)
    printed_extents = set()
    independent_terminal_widths = set()
    terminal_changes = _terminal_contour_changes(left, right)
    terminal_uses = defaultdict(list)
    # Older Component Editor output can recenter the geometry alone. Only the
    # full saved-frame proof can account for an IPC offset in that profile.
    match_centered_ipc = (format, version) != ('elixml', '4.9.5.0')
    ipc_zero_print = ((version == '4.3.0.5' and (format == 'libxml' or native_input))
                      or (format, version) == ('elixml', '5.3.5.1'))

    frame_positions = set()
    legacy_frame_rows = defaultdict(set)
    text_without_body_bounds = set()
    polygon_dimensions = set()

    def retain_syntax(pair):
        old, new = pair
        syntax[_xml_wire_pair(old.path + '/@0', new.path + '/@0')] = rule

    def retain_extents(path, old, new, *, footprint=False):
        for field in ('Width', 'Height'):
            original, saved = (_xml_attribute(row, field) for row in (old, new))
            if original is None or saved is None:
                continue
            extent = path+'/'+field
            if original.values != saved.values:
                pair = _xml_precision_pair(old, new, field)
                if pair is not None:
                    retain_syntax(pair)
                    printed_extents.add(extent)
                elif not footprint:
                    continue
                # The footprint model computes its extent from its geometry.
                # The printed declaration remains subject to its own comparison.
            expected, actual = left.get(extent), right.get(extent)
            authored = source.get(extent, None if extent in output else actual)
            if (expected is None or actual is None or expected == actual
                    or expected[:2] != ('number', '') or actual[:2] != ('number', '')):
                continue
            measured = None if footprint else (symbol_extents or {}).get(path)
            if measured is not None:
                axis = field.lower()
                reference_size, output_size, input_size = (getattr(body, axis) for body in measured)
                if ((reference_size, output_size) != (expected[2], actual[2])
                        or not _number_equals(saved.values[0], units.from_shared(input_size))):
                    continue
            elif (authored is None or authored[:2] != ('number', '')
                    or not footprint and any(not _number_equals(saved.values[0], units.from_shared(fact[2]))
                                             for fact in (actual, authored))):
                continue
            extents[path].append(extent)

    def retain_length(pair, path, sign=1, *, saved_sign=None):
        old, new = pair
        if saved_sign is None:
            saved_sign = sign
        displayed = (old.values[0], new.values[0])
        expected = (*length, sign * units.to_shared(displayed[0]))
        actual = (*length, saved_sign * units.to_shared(displayed[1]))
        unchanged_on_read = expected == actual and path not in left and path not in right
        if not unchanged_on_read and (left.get(path) != expected or right.get(path) != actual):
            return False
        authored = source.get(path, None if path in output else actual)
        if authored is not None and authored[:2] == length and _number_equals(
                displayed[1], saved_sign * units.from_shared(authored[2])):
            if expected != actual:
                model[path] = rule
            retain_syntax(pair)
            return True
        return False

    def retain_stack_size(first, last, owner, suffix):
        for axis in ('Width', 'Height'):
            if (pair := _xml_precision_pair(first, last, axis)) is not None:
                retain_length(pair, owner+'/Pad'+axis+suffix)

    def retain_derived_diameter(diameter, companion, old, new, attribute):
        if (model.get(diameter) == rule
                and all(_xml_attribute(row, attribute) is None for row in (old, new))
                and all(facts.get(companion) == facts.get(diameter) for facts in (left, right, source, output))):
            model[companion] = rule

    def retain_angle(pair, path):
        radians = ('number', 'radians')
        expected, actual = ((*radians, float(row.values[0])) for row in pair)
        authored = source.get(path, None if path in output else actual)
        if authored != actual or not _number_equals(pair[1].values[0], actual[2]):
            return False
        if expected == actual and path not in left and path not in right:
            retain_syntax(pair)
            return True
        elif left.get(path) == expected and right.get(path) == actual:
            model[path] = rule
            retain_syntax(pair)
            return True
        return False

    def retain_terminal_angle(first, last, path, sign):
        if not native_input:
            return False
        pair = tuple(_xml_attribute(row, 'Angle') for row in (first, last))
        if any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit for row in pair):
            return False
        a, b = pair
        expected, actual = (('number', 'angle', sign*float(row.values[0])) for row in pair)
        authored = source.get(path, None if path in output else actual)
        if (authored != actual or abs(actual[2]) > _BINARY_COORDINATE_LIMIT
                or not _number_equals(b.values[0], sign*actual[2])):
            return False
        # Apply the canonical style's sign after measuring the angle in the
        # pad frame. The library retains the authored terminal angle.
        stored_angle = _binary_degree_angle(actual[2])
        angle = stored_angle % math.tau
        if angle == math.tau:
            angle = 0.
        printed = decimal_scale(Decimal(str(angle)), 6).to_integral_value(rounding=ROUND_HALF_EVEN)
        if not _number_equals(a.values[0], sign*decimal_scale(printed, -6)):
            # A full turn can be printed as the upper endpoint of the range.
            if stored_angle != math.tau or not _xml_measurement_prints_as(
                    a.values[0], Decimal(str(sign*stored_angle)), 6):
                return False
        if expected != actual:
            if left.get(path) != expected or right.get(path) != actual:
                return False
            model[path] = _LIBRARY_XML_TERMINAL_ANGLE
        syntax[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _LIBRARY_XML_TERMINAL_ANGLE
        return True

    def drawing_frame_axes(path, old, new):
        origins = frame_origins.get(path)
        anchors = tuple(row.child('Origin') for row in (old, new))
        if origins is None or any(anchor is None for anchor in anchors):
            return {}
        result = {}
        for axis, sign in (('X', 1), ('Y', -1)):
            values = tuple(_xml_key(row, axis) for row in anchors)
            if not all(type(value) in (int, float, Decimal) for value in (*values, *origins[axis])):
                continue
            if values[0] == values[1] or _xml_precision_pair(*anchors, axis, include_zero=True) is not None:
                result[axis] = tuple(zip((sign * units.to_shared(value) for value in values), origins[axis]))
        return result

    def stage_frame_point(candidates, path, pair, sign, direct):
        if pair is None or any(row is None for row in pair):
            return False
        a, b = left.get(path), right.get(path)
        authored = source.get(path, None if path in output else b)
        if any(fact is None or fact[:2] != length for fact in (a, b, authored)):
            return False
        wire = tuple(sign * units.to_shared(row.values[0]) for row in pair)
        if authored != b and (b[2] != wire[1] or
                              not _number_equals(pair[1].values[0], sign*units.from_shared(authored[2]))):
            return False
        candidates.append((path, wire, (a[2], b[2]), pair, direct))
        return True

    def retain_points(table, first, last, x_sign=1, *, verify=False, frame_points=None, saved_x_sign=None):
        points = tuple(row.child('Points') for row in (first, last))
        if any(row is None for row in points):
            return False
        prior, saved = (row.children() for row in points)
        if tuple(row.kind for row in prior) != tuple(row.kind for row in saved):
            return False
        equivalent = True
        for index, (u, v) in enumerate(zip(prior, saved), 1):
            if u.kind not in ('Point', 'Item') or _xml_contents(u, ('X', 'Y')) != _xml_contents(v, ('X', 'Y')):
                equivalent = False
                continue
            for axis, sign in (('X', x_sign), ('Y', -1)):
                path = f'{table}/pt[{index}]/{axis}'
                if path in frame_positions:
                    continue
                same = _xml_key(u, axis) == _xml_key(v, axis)
                changed = left.get(path) != right.get(path)
                if same and not changed:
                    continue
                saved_sign = saved_x_sign if axis == 'X' and saved_x_sign is not None else sign
                pair = (tuple(_xml_attribute(row, axis) for row in (u, v)) if same
                        else _xml_precision_pair(u, v, axis, include_zero=True, reflected=sign != saved_sign))
                direct = not same and pair is not None and retain_length(pair, path, sign, saved_sign=saved_sign)
                if (frame_points is not None and axis in frame_points and changed
                        and stage_frame_point(frame_points[axis], path, pair, sign, direct)):
                    continue
                if not direct and (not same or verify):
                    equivalent = False
        return equivalent or not verify

    def retained_corner(owner, first, last):
        raw = _xml_attribute(last, 'Corner')
        path = owner+'/PadCorner'
        if (first.child('Corner') is not None or raw is None or raw.arguments[0].kind != 'number'
                or raw.arguments[0].unit or left.get(path) != ('number', 'percent', 0)):
            return None
        authored = source.get(path, None if path in output else right.get(path))
        if (authored is None or authored[:2] != ('number', 'percent') or authored != right.get(path)
                or not _number_equals(raw.values[0], authored[2])):
            return None
        return raw

    def retain_polygon_corner(owner, first, last, table, x_sign):
        raw = retained_corner(owner, first, last)
        if raw is None or owner+'/PadShape_New' in output:
            return
        changed = {field for field in output if field.startswith(table+'/')}
        if changed:
            for index, vertex in enumerate(_xml_contour_vertices(last), 1):
                for axis, sign, coordinate in zip(('X', 'Y'), (x_sign, -1), vertex, strict=True):
                    field = f'{table}/pt[{index}]/{axis}'
                    if field not in changed:
                        continue
                    saved = output[field]
                    original = source.get(field)
                    if (original is None or original[:2] != length or saved[:2] != length
                            or not _exact_xml_length(coordinate, original[2], saved[2], units, sign)):
                        return
                    changed.remove(field)
            if changed:
                return
        model[owner+'/PadCorner'] = _STANDALONE_POLYGON_CORNER
        syntax.update(_xml_relative_style_rules(first, last, _xml_subtree_rules(raw, _STANDALONE_POLYGON_CORNER)))

    def retain_stack_corner(owner, first, last, suffix):
        shape = _xml_key(first, 'Shape')
        path = owner+'/PadCorner'
        if (path not in right or shape not in ('D-shape', 'Obround', 'Rectangle')
                or owner+('/PadShape_New' if suffix else '/PadShape') in output
                or first.child('Points') is not None):
            return
        omit = ()
        if last.child('Points') is not None:
            table = owner+('/PadPoints_New[1]/' if suffix else '/PadPoints[1]/')
            changes = {field for field in left.keys() | right.keys() if field.startswith(table)}
            if not changes or any(style_rules.get(field) != _STANDALONE_INACTIVE_CONTOUR for field in changes):
                return
            omit = ('Points',)
        if (_xml_contents(first, ('Width', 'Height', 'Corner'))
                != _xml_contents(last, ('Width', 'Height', 'Corner'), omit_elements=omit)):
            return
        if shape == 'Rectangle':
            old, new = (_xml_attribute(row, 'Corner') for row in (first, last))
            if any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit
                   or not 0 < row.values[0] <= 50 for row in (old, new)):
                return
            a, b = (row.arguments[0].value for row in (old, new))
            print_step = Decimal('.001')
            if (a == b or a != a.quantize(Decimal('.0001')) or b != b.quantize(Decimal('.0001'))
                    or (a != a.quantize(print_step) and b != b.quantize(print_step))
                    or abs(a - b) > print_step / 2):
                return
            expected, actual = (('number', 'percent', value) for value in (float(a), float(b)))
            if (left.get(path) != expected or right.get(path) != actual
                    or source.get(path, None if path in output else actual) != actual):
                return
            corner_rule = _STANDALONE_CORNER_PRECISION
            wire_rules = {_xml_wire_pair(old.path+'/@0', new.path+'/@0'): corner_rule}
        elif (raw := retained_corner(owner, first, last)) is not None:
            corner_rule = _STANDALONE_INACTIVE_CORNER
            wire_rules = _xml_relative_style_rules(first, last, _xml_subtree_rules(raw, corner_rule))
        else:
            return
        if any(reference_xml_retained_length(first, last, axis, 1, owner, units, 6, left, right, input_delta,
                                             model_field='Pad'+axis+suffix, positive=True, allow_equal=True) is None
               for axis in ('Width', 'Height')):
            return
        model[path] = corner_rule
        syntax.update(wire_rules)

    def retain_centered_points(axes, frame_points):
        equivalent = True
        for axis, points in frame_points.items():
            if all(direct for _, _, _, _, direct in points):
                continue
            for side, (anchor_wire, anchor_model) in enumerate(axes[axis]):
                wire = {'origin': anchor_wire, **{p: w[side] for p, w, _, _, _ in points}}
                values = {'origin': anchor_model, **{p: v[side] for p, _, v, _, _ in points}}
                if not shared_decode_shift(wire, values):
                    equivalent = False
                    break
            else:
                for position, _, _, (a, b), direct in points:
                    if not direct:
                        model[position] = _LIBRARY_XML_CENTERED_FRAME
                        syntax[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _LIBRARY_XML_CENTERED_FRAME
        return equivalent

    def matching_dimension_targets(owner):
        fields = ('@record', 'Enabled', *_FOOTPRINT_DIMENSION_IDENTITY)
        return all(left.get(path) == right.get(path) and source.get(path) == output.get(path)
                   for path in (owner+'/'+name for name in fields))

    def retain_drawings(path, old, new, *, footprint=False):
        first, last = (_xml_records(row, 'Shapes', 'Shape') for row in (old, new))
        if len(first) != len(last):
            return
        allow_attached = format == 'libxml' or version in ('4.9.5.0', '5.3.5.1')
        if footprint and format == 'elixml' and native_input and version == '4.3.0.5':
            old_dimensions, new_dimensions = (_xml_records(row, 'Dimensions', 'Dimension') for row in (old, new))
            allow_attached = len(old_dimensions) == len(new_dimensions) and all(
                matching_dimension_targets(f'{path}/Dimensions[1]/Dimension[{i}]')
                for i in range(1, len(old_dimensions)+1))
        keys, attached = (_library_xml_drawing_key_projection(old, new, first, last,
                          allow_attached=allow_attached, pair_paths=True)
                          if footprint else ({}, False))
        axes = drawing_frame_axes(path, old, new) if footprint else {}
        frame_points = {axis: [] for axis in axes}
        width = 'Width' if footprint else 'PenWidth'
        rounded_text_angle = version == '4.3.0.5' and (format == 'libxml' or (footprint and native_input))
        key_attribute = ('Id',) if keys else ()
        equivalent = True
        verified_keys = set()
        for ordinal, (a, b) in enumerate(zip(first, last), 1):
            kind = _xml_key(a, 'Type')
            text = kind == 'Text'
            drawing_attributes = key_attribute if text else (*key_attribute, 'LineWidth', 'Locked')
            angle = _xml_precision_pair(a, b, 'Angle') if text and rounded_text_angle else None
            if angle is not None:
                drawing_attributes += ('Angle',)
            if (kind is None or _xml_contents(a, drawing_attributes, omit_elements=('Points',))
                    != _xml_contents(b, drawing_attributes, omit_elements=('Points',))):
                equivalent = False
                continue
            owner = path+f'/Shapes[1]/Shape[{ordinal}]'
            identity = ('@record', 'Type', 'Locked', 'Layer', 'Group', 'Pad', 'AllLayers')
            if text:
                identity += ('Enabled',)
            if any(left.get(p) != right.get(p) or source.get(p) != output.get(p)
                   for p in (owner+'/'+name for name in identity)):
                equivalent = False
                continue
            if text:
                text_without_body_bounds.add(owner)
                if angle is not None and not retain_angle(angle, owner+'/TextAngle'):
                    equivalent = False
                elif not retain_points(owner+'/Points_New[1]', a, b, verify=True):
                    equivalent = False
                elif keys and not attached:
                    earlier, saved = (_xml_attribute(row, 'Id').path+'/@0' for row in (a, b))
                    verified_keys.add(_xml_wire_pair(earlier, saved))
                continue
            if not retain_points(owner+'/Points_New[1]', a, b, verify=bool(keys), frame_points=frame_points):
                equivalent = False
                continue
            if (pair := _xml_precision_pair(a, b, 'LineWidth')) is not None:
                width_matches = retain_length(pair, owner+'/'+width)
            else:
                width_matches = (_xml_key(a, 'LineWidth') == _xml_key(b, 'LineWidth')
                                 and left.get(owner+'/'+width) == right.get(owner+'/'+width))
            if not width_matches:
                equivalent = False
            elif keys and not attached:
                earlier, saved = (_xml_attribute(row, 'Id').path+'/@0' for row in (a, b))
                verified_keys.add(_xml_wire_pair(earlier, saved))
        if retain_centered_points(axes, frame_points):
            if equivalent:
                syntax.update(keys)
            elif not attached:
                syntax.update({field: keys[field] for field in verified_keys & keys.keys()})

    def retain_symbol_pins(path, component, old, new):
        first, last = (_xml_records(row, 'Pins', 'Pin') for row in (old, new))
        if len(first) != len(last):
            return
        lengths = (('X', 'X', 1), ('Y', 'Y', -1), ('Length', 'Length', 1),
                   ('NumXShift', 'PinNumXShift', 1), ('NumYShift', 'PinNumYShift', -1),
                   ('NameXShift', 'PinNameXShift', 1), ('NameYShift', 'PinNameYShift', -1))
        fields = tuple(field for field, _, _ in lengths)
        identities = ('@record', 'Name', 'StringNumber', 'Orientation', 'Type', 'ElectricType', 'Pad', 'Group')
        for ordinal, (a, b) in enumerate(zip(first, last), 1):
            pin_path = path+f'/Pins[1]/Pin[{ordinal}]'
            owner = pin_path+'/'
            if any(left.get(p) != right.get(p) or source.get(p) != output.get(p)
                   for p in (owner+name for name in identities)):
                continue
            unassigned = (elixml_unassigned_pad_spelling(a, b) and source_model is not None
                          and len(authored := source_model.select(pin_path)) == 1 and authored[0].get('Pad') is None)
            independent_fields = fields
            if (_xml_key(a, 'PadId') != _xml_key(b, 'PadId')
                    and (unassigned or component+'/Pattern[1]' in verified_component_pads())):
                independent_fields += ('PadId',)
            if _xml_contents(a, independent_fields) != _xml_contents(b, independent_fields):
                continue
            if unassigned:
                old_key, new_key = (_xml_attribute(pin, 'PadId').path+'/@0' for pin in (a, b))
                syntax[_xml_wire_pair(old_key, new_key)] = ELIXML_UNASSIGNED_PAD_RULE
            for name, field, sign in lengths:
                if (pair := _xml_precision_pair(a, b, name)) is not None:
                    retain_length(pair, owner+field, sign)

    def authored_terminal_length(old, new, field, path, *, sign=1, positive=False):
        tokens = tuple(_xml_attribute(row, field) for row in (old, new))
        if any(token is None or token.arguments[0].kind != 'number'
               or token.arguments[0].unit or (positive and token.values[0] <= 0) for token in tokens):
            return False
        earlier, saved = (token.values[0] for token in tokens)
        expected, actual = ((*length, sign*units.to_shared(value)) for value in (earlier, saved))
        authored = source.get(path, None if path in output else actual)
        return (left.get(path) == expected and right.get(path) == actual and authored is not None
                and authored[:2] == length and _number_equals(saved, sign*units.from_shared(authored[2])))

    def retain_terminals(path, old, new, x_sign, *, saved_x_sign=None):
        first, last = (_xml_records(row, 'Terminals', 'Terminal') for row in (old, new))
        if len(first) != len(last):
            return
        for ordinal, (a, b) in enumerate(zip(first, last), 1):
            if any(_xml_key(a, name) != _xml_key(b, name) for name in ('Shape', 'Corner')):
                continue
            owner = path+f'/PadTerminal[{ordinal}]/'
            same_geometry = all(left.get(owner+name) == right.get(owner+name)
                                and source.get(owner+name) == output.get(owner+name)
                                for name in ('@record', 'Type', 'ShapeCorner'))
            if _xml_key(a, 'Angle') != _xml_key(b, 'Angle'):
                if not same_geometry or not retain_terminal_angle(a, b, owner+'Angle', x_sign):
                    continue
            elif (left.get(owner+'Angle') != right.get(owner+'Angle')
                  or source.get(owner+'Angle') != output.get(owner+'Angle')):
                same_geometry = False
            unverified_lengths = set()
            for name, field, sign in (('X', 'X', x_sign), ('Y', 'Y', -1),
                                      ('Width', 'ShapeWidth', 1), ('Height', 'ShapeHeight', 1)):
                saved_sign = saved_x_sign if name == 'X' and saved_x_sign is not None else sign
                if (pair := _xml_precision_pair(a, b, name, reflected=sign != saved_sign)) is not None:
                    if not retain_length(pair, owner+field, sign, saved_sign=saved_sign):
                        unverified_lengths.add(name)
                elif (_xml_key(a, name) != _xml_key(b, name) or left.get(owner+field) != right.get(owner+field)
                      or source.get(owner+field) != output.get(owner+field)):
                    unverified_lengths.add(name)
                    if (name == 'Width' and native_input and format == 'libxml'
                            and '/Pads[1]/' in path and _xml_key(a, 'Shape') == 'Rectangle'
                            and authored_terminal_length(a, b, name, owner+field, positive=True)):
                        independent_terminal_widths.add(owner+field)
            matching_lengths = same_geometry and not unverified_lengths
            if terminal_changes and same_geometry:
                shape = _xml_key(a, 'Shape')
                # Another matched user can supply the shared outline even when
                # this pad retains an independent authored Y offset.
                if shape == 'Rectangle' and (matching_lengths or (
                        native_input and version in ('4.3.0.5', '5.3.5.1') and unverified_lengths == {'Y'}
                        and saved_x_sign in (None, x_sign)
                        and authored_terminal_length(a, b, 'Y', owner+'Y', sign=-1))):
                    terminal_uses[a.path, _STANDALONE_SHARED_TERMINAL].append(
                        (owner+'ShapePoints[1]', a, b, x_sign, matching_lengths))
                if (shape == 'Obround' and matching_lengths and native_input and format == 'libxml'
                        and saved_x_sign in (None, x_sign)
                        and source.get(owner+'ShapeWidth') == source.get(owner+'ShapeHeight')
                        and _xml_circular_terminal(a) and _xml_circular_terminal(b)):
                    terminal_uses[a.path, _STANDALONE_SHARED_CIRCULAR_TERMINAL].append(
                        (owner+'ShapePoints[1]', a, b, x_sign, True))
            if (native_input and format == 'elixml' and version == '4.3.0.5' and source_model is not None
                    and matching_lengths and (paths := terminal_changes.get(owner+'ShapePoints[1]'))):
                if verified := _round_terminal_outline(a, b, owner, paths, left, right, source_model, units):
                    model.update(dict.fromkeys(paths, ELIXML_ROUND_TERMINAL_OUTLINE))
                    syntax.update(verified)
            retain_points(owner+'ShapePoints[1]', a, b, x_sign, saved_x_sign=saved_x_sign)

    def retain_mask(path, old_style, new_style, x_sign):
        old, new = (style.child('MaskPaste') for style in (old_style, new_style))
        fields = ('TopMask', 'BotMask', 'TopPaste', 'BotPaste')
        modes = tuple(tuple((_xml_key(row, field) or 'Common') if row is not None else 'Common'
                            for field in fields) for row in (old, new))
        if new is None or modes[0] != modes[1]:
            return
        if old is not None:
            measured = _XML_PASTE_DIMENSIONS | {'CustomSwell': 'CustomSwell_New', 'CustomShrink': 'CustomShrink_New'}
            for name, field in measured.items():
                if (pair := _xml_precision_pair(old, new, name)) is not None:
                    retain_length(pair, path+'/'+field)
            if x_sign == 1:
                for side, mode in zip(('Top', 'Bot'), modes[0][2:]):
                    if mode != 'Segments':
                        continue
                    original, written = (_xml_records(row, side+'Segments', 'Item') for row in (old, new))
                    if len(original) != len(written):
                        continue
                    measures = ('X1', 'Y1', 'X2', 'Y2')
                    for index, (a, b) in enumerate(zip(original, written), 1):
                        if _xml_contents(a, measures) != _xml_contents(b, measures):
                            continue
                        owner = f'{path}/PadMask_{side}Segments[1]/pt[{index}]/'
                        for name in measures:
                            if (pair := _xml_precision_pair(a, b, name)) is not None:
                                retain_length(pair, owner+name, -1 if name.startswith('Y') else 1)

        if 'Segments' in modes[0][2:]:
            return
        omitted = []
        for name, field in (_XML_PASTE_DIMENSIONS | {'Segment_Percent': 'PadMask_Percent'}).items():
            if old is not None and old.children(name):
                continue
            saved = _xml_attribute(new, name)
            if saved is None or saved.arguments[0].kind != 'number' or saved.arguments[0].unit:
                continue
            percent = name == 'Segment_Percent'
            kind = ('number', 'percent') if percent else length
            actual = (*kind, float(saved.values[0]) if percent else units.to_shared(saved.values[0]))
            key = path+'/'+field
            if ((key in left or key in right) and
                    (right.get(key) != actual or left.get(key, ())[:2] != kind)):
                continue
            authored = source.get(key, None if key in output else actual)
            if authored is None or authored[:2] != kind:
                continue
            displayed = authored[2] if percent else units.from_shared(authored[2])
            if not _number_equals(saved.values[0], displayed):
                continue
            if left.get(key) != right.get(key):
                model[key] = _STANDALONE_INACTIVE_PASTE
            omitted.append(saved.path)

        style_syntax = {}
        for attribute in omitted:
            style_syntax.update(dict.fromkeys((attribute, attribute+'/@content', attribute+'/@0'),
                                              _STANDALONE_INACTIVE_PASTE))
        items = set(omitted)
        inactive_paste_profile = (format, version) in (('libxml', '4.3.0.5'), ('libxml', '5.3.5.1'), ('elixml', '4.3.0.5'))
        if inactive_paste_profile and native_input and x_sign == 1:
            states = ('DisableTopPaste', 'DisableBottomPaste') if '/Pads[1]/' in path else ('TopPaste_State', 'BotPaste_State')
            for side, mode, state in zip(('Top', 'Bot'), modes[0][2:], states, strict=True):
                tag = side+'Segments'
                segments = new.children(tag)
                setting = path+'/'+state
                if (mode != 'Common' or len(segments) != 1 or (old is not None and old.children(tag))
                        or source.get(setting) != output.get(setting) or left.get(setting) != right.get(setting)):
                    continue
                block, = segments
                table = f'{path}/PadMask_{side}Segments[1]'
                retained = _retained_paste_segment_facts(block, table, left, right, input_delta, units)
                if not retained:
                    continue
                model.update(dict.fromkeys(retained, _STANDALONE_INACTIVE_PASTE))
                style_syntax.update(_xml_subtree_rules(block, _STANDALONE_INACTIVE_PASTE))
                items.add(block.path)
        if old is None and items and items == {item.path for item in new.items}:
            style_syntax.update(dict.fromkeys((new.path, new.path+'/@content'), _STANDALONE_INACTIVE_PASTE))
            def other_elements(style):
                return tuple(row.kind for row in style.children() if row.kind != 'MaskPaste'
                             and xml.syntax_role(row) not in ('attribute', 'comment', 'instruction'))

            if (not old_style.arguments and not new_style.arguments
                    and other_elements(old_style) == other_elements(new_style)):
                style_syntax[new_style.path+'/@content'] = _STANDALONE_INACTIVE_PASTE
        syntax.update(_xml_relative_style_rules(old_style, new_style, style_syntax))

    def retain_drill_defaults(owner, old, new):
        names = ('HoleType', 'Hole', 'HoleH')
        previous, current = (tuple(_xml_key(row, field) for field in names) for row in (old, new))
        kind = _xml_key(old, 'Type')
        if kind == 'Surface' and previous == (None, None, None):
            eligible = tuple(field for field, saved, default in zip(names, current, ('Round', 0, 0))
                             if saved == default)
        elif (kind == 'Through' and previous[0] == current[0] == 'Round'
              and previous[1] is not None and current[1] is not None
              and previous[2] is None and current[2] == current[1]):
            eligible = ('HoleH',)
        else:
            return
        for field in eligible:
            attribute = _xml_attribute(new, field)
            if attribute is None:
                continue
            path = owner+'/Pad'+field
            a, b = left.get(path), right.get(path)
            authored, actual = source.get(path), output.get(path)
            if authored != actual:
                if (field == 'HoleType' or authored is None or actual is None or authored[:2] != length
                        or actual != (*length, units.to_shared(attribute.values[0]))
                        or not _number_equals(attribute.values[0], units.from_shared(authored[2]))):
                    continue
            if a != b:
                # The round hole height follows its diameter on both sides.
                diameter = owner+'/PadHole'
                if (field != 'HoleH' or kind != 'Through' or model.get(diameter) != rule
                        or a != left.get(diameter) or b != right.get(diameter)):
                    continue
                model[path] = _STANDALONE_DRILL_DEFAULTS
            paths = tuple(attribute.path + suffix for suffix in ('', '/@0', '/@content'))
            syntax.update(_xml_relative_style_rules(old, new, dict.fromkeys(paths, _STANDALONE_DRILL_DEFAULTS)))

    def retain_drill(owner, old, new, *, fiducial=False):
        drill = _xml_key(old, 'HoleType') or 'Round'
        if (drill == (_xml_key(new, 'HoleType') or 'Round')
                and (_xml_key(old, 'Type') == 'Through' and drill in ('Round', 'Obround')
                     or fiducial and drill == 'Round')):
            fields = ('Hole', 'HoleH') if drill == 'Obround' else ('Hole',)
            for field in fields:
                if (pair := _xml_precision_pair(old, new, field)) is not None:
                    retain_length(pair, owner+'/Pad'+field)
            if fiducial:
                retain_derived_diameter(owner+'/PadHole', owner+'/PadHoleH', old, new, 'HoleH')
        retain_drill_defaults(owner, old, new)

    def retain_lengths_with_empty_shape(owner, old_style, new_style, old, new):
        shape = owner+'/PadShape'
        saved = right.get(shape)
        if (_xml_key(old_style, 'Type') != 'Through' or _xml_key(old, 'Shape') != ''
                or saved is None or type(saved[2]) is not int or _xml_key(new, 'Shape') != str(saved[2])
                or source.get(shape, None if shape in output else saved) != saved
                or any(row.child('Points') is not None for row in (old, new))
                or any(row.child('Terminals') is not None for row in (old_style, new_style))
                or _xml_contents(old, ('Shape', 'Width', 'Height')) != _xml_contents(new, ('Shape', 'Width', 'Height'))):
            return
        # Verify the explicit stored sizes and drill for this preset. The
        # missing contour identity remains an independent comparison finding.
        retain_stack_size(old, new, owner, '')
        retain_drill(owner, old_style, new_style)

    def retain_origin(path, old, new, *, symbol=False):
        first_origin, last_origin = (row.child('Origin') for row in (old, new))
        if (first_origin is not None and last_origin is not None
                and _xml_contents(first_origin, ('X', 'Y')) == _xml_contents(last_origin, ('X', 'Y'))):
            for axis, sign in (('X', 1), ('Y', -1)):
                if (pair := _xml_precision_pair(first_origin, last_origin, axis, include_zero=True)) is not None:
                    retain_length(pair, path+('/Origin_' if symbol else '/Origin')+axis, sign)

    def retain_origin_and_holes(path, old, new):
        retain_origin(path, old, new)
        first, last = (_xml_records(row, 'Holes', 'Hole') for row in (old, new))
        if len(first) != len(last):
            return
        keys = _library_xml_hole_key_projection(old, new, first, last)
        fields = (('X', 1), ('Y', -1), ('Diam', 1), ('HoleDiam', 1))
        measured = tuple(name for name, _ in fields)
        attributes = (*measured, 'Id') if keys else measured
        axes = drawing_frame_axes(path, old, new)
        frame_points = {axis: [] for axis in axes}
        equivalent = True
        for ordinal, (a, b) in enumerate(zip(first, last), 1):
            if (not keys and not _same_xml_id(a, b)) or _xml_contents(a, attributes) != _xml_contents(b, attributes):
                equivalent = False
                continue
            owner = path+f'/Holes[1]/Hole[{ordinal}]/'
            if any(left.get(p) != right.get(p) or source.get(p) != output.get(p)
                   for p in (owner+name for name in ('@record', 'Enabled', 'Locked', 'Group'))):
                equivalent = False
                continue
            for name, sign in fields:
                field = owner+name
                if field in frame_positions:
                    continue
                same = _xml_key(a, name) == _xml_key(b, name)
                changed = left.get(field) != right.get(field)
                if same and not changed:
                    continue
                pair = tuple(_xml_attribute(row, name) for row in (a, b)) if same else _xml_precision_pair(a, b, name)
                direct = not same and pair is not None and retain_length(pair, field, sign)
                if name in frame_points and changed and stage_frame_point(frame_points[name], field, pair, sign, direct):
                    continue
                if not direct:
                    equivalent = False
        if retain_centered_points(axes, frame_points) and equivalent:
            syntax.update(keys)

    def retain_group_positions(path, old, new):
        first, last = ([row for row in _xml_records(pattern, 'Groups', 'Group') if _xml_key(row, 'Enabled') is not False]
                       for pattern in (old, new))
        if len(first) != len(last):
            return
        axes = ('X', 'Y')
        for index, (a, b) in enumerate(zip(first, last), 1):
            owner = path+f'/Pattern_Groups[1]/pt[{index}]'
            if owner not in positioned_groups or _xml_contents(a, axes) != _xml_contents(b, axes):
                continue
            for axis, sign in zip(axes, (1, -1)):
                pair = _xml_precision_pair(a, b, axis)
                position, view = owner+'/Position.'+axis, owner+'/'+axis
                if pair is not None and retain_length(pair, position, sign):
                    if all(position in facts and facts.get(view) == ('number', '', facts[position][2])
                           for facts in (left, right)):
                        model[view] = rule

    def retain_dimensions(path, old, new):
        first, last = (_xml_records(row, 'Dimensions', 'Dimension') for row in (old, new))
        if len(first) != len(last):
            return
        for index, (a, b) in enumerate(zip(first, last), 1):
            owner = path+f'/Dimensions[1]/Dimension[{index}]'
            if not matching_dimension_targets(owner):
                continue
            for name in ('ArrowSize', 'X1', 'Y1', 'X2', 'Y2', 'XD', 'YD'):
                if (pair := _xml_precision_pair(a, b, name)) is not None:
                    retain_length(pair, owner+'/'+name, -1 if name.startswith('Y') else 1)
            if source_model is None or format != 'libxml':
                continue
            try:
                dimension = source_model.one(owner)
            except LookupError:
                continue
            for side in ('1', '2'):
                for old_selector, new_selector in libxml_detached_dimension_selectors(a, b, (dimension,), side):
                    address = _xml_wire_pair(old_selector.path+'/@0', new_selector.path+'/@0')
                    syntax[address] = LIBXML_DETACHED_DIMENSION_SELECTORS

    patterns = tuple(_standalone_xml_patterns(tree) for tree in (before, after))
    identities = tuple(Counter(map(_standalone_pattern_identity, table.values())) for table in patterns)
    repeated_matches = (_libxml_distinct_repeated_footprints(*patterns)
                        if native_input and (format, version) == ('libxml', '4.3.0.5') else set())
    catalogs = tuple(_xml_pad_styles(tree, scope) for tree in (before, after))
    component_pads = None

    def verified_component_pads():
        nonlocal component_pads
        if component_pads is None:
            grid_axis = None
            if native_input and version == '4.3.0.5':
                grid_axis = _legacy_elixml_pad_anchor_axis((units, units), pad_frame_axis)

            geometry_source = source_model if native_input and version in _LEGACY_FOOTPRINT_XML_PROFILES else None
            component_pads, _ = _elixml_pad_projections(before, after, match_unchanged=True, grid_axis=grid_axis,
                                                        geometry_source=geometry_source)
        return component_pads

    unnamed = _standalone_unnamed_path(*patterns) if format == 'libxml' else None
    for path in patterns[0].keys() & patterns[1].keys():
        old, new = (table[path] for table in patterns)
        identity = _standalone_pattern_identity(old)
        if (_xml_key(old, 'Type') != _xml_key(new, 'Type')
                or not _standalone_pattern_identity_matches(identity, _standalone_pattern_identity(new),
                                                            allow_unnamed=path == unnamed)):
            continue
        unambiguous = not identity[0] or all(count[identity] == 1 for count in identities)
        if not unambiguous and path not in repeated_matches and (format == 'libxml' or path not in verified_component_pads()):
            continue
        modeled, serialized, matched = _xml_footprint_frame_projections(path, old, new, left, right, input_delta,
                                                                      frame_origins.get(path), units,
                                                                      match_centered_ipc=match_centered_ipc,
                                                                      allow_zero_ipc=ipc_zero_print,
                                                                      source_model=source_model if native_input else None,
                                                                      attached=format == 'elixml',
                                                                      normalized_vertices=normalized_vertices,
                                                                      legacy_frames=legacy_frames if version == '4.3.0.5' else None)
        model.update(modeled)
        for field, proof in serialized.items():
            if proof == _LIBRARY_XML_LEGACY_BINARY_FRAME:
                legacy_frame_rows[old.path, new.path, field].add(path)
            else:
                syntax[field] = proof
        frame_positions.update(matched)
        retain_drawings(path, old, new, footprint=True)
        retain_origin_and_holes(path, old, new)
        if native_input and version == '4.3.0.5':
            retain_dimensions(path, old, new)
        if positioned_groups:
            retain_group_positions(path, old, new)
        # A standalone XML frame can include a fiducial mask. The model
        # extent is computed from its copper geometry and checked below.
        retain_extents(path, old, new, footprint=True)
        if all(_xml_key(old, key) == _xml_key(new, key) for key in ('Int1', 'Int2', 'Orientation', 'LockTypeChange')):
            for index in ('1', '2', '3'):
                if (pair := _xml_precision_pair(old, new, 'Float'+index)) is not None:
                    retain_length(pair, path+'/Spacing'+index)

        first_model, last_model = old.child('Model3D'), new.child('Model3D')
        if (first_model is not None and last_model is not None
                and all(_xml_key(first_model, field) == _xml_key(last_model, field) for field in ('Type', 'Units'))):
            placement = path + '/Model3D[1]'
            filenames = tuple(_xml_contents(file) if (file := row.child('Filename')) is not None else None
                              for row in (first_model, last_model))
            if filenames[0] == filenames[1]:
                if (pair := _xml_precision_pair(first_model, last_model, 'AutoHeight')) is not None:
                    retain_length(pair, placement+'/AutoHeight')
            for field, sign in (('IPC_XOff', 1), ('IPC_YOff', -1)):
                if (pair := _xml_precision_pair(first_model, last_model, field, include_zero=ipc_zero_print)) is not None:
                    retain_length(pair, placement + '/' + field, sign)
            first_offset, last_offset = first_model.child('Offset'), last_model.child('Offset')
            if first_offset is not None and last_offset is not None:
                for axis, sign in (('X', 1), ('Y', -1), ('Z', 1)):
                    if (pair := _xml_precision_pair(first_offset, last_offset, axis)) is not None:
                        retain_length(pair, placement + '/Offset[1]/' + axis, sign)

        old_pads, new_pads = (_xml_records(row, 'Pads', 'Pad') for row in (old, new))
        if len(old_pads) != len(new_pads):
            continue
        selectors = zip((old.child('DefPad'), *old_pads), (new.child('DefPad'), *new_pads))
        for index, (first, last) in enumerate(selectors):
            if first is None or last is None:
                continue
            is_pad = first.kind == 'Pad'
            owner = path + last.path[len(new.path):] if is_pad else path
            same_key = _xml_key(first, 'Id') == _xml_key(last, 'Id')
            if is_pad:
                if (first.scalar('Number') != last.scalar('Number')
                        or any(_xml_key(first, key) != _xml_key(last, key) for key in ('Side', 'Group'))):
                    continue
                if not same_key:
                    if format == 'libxml':
                        if last.path+'/Id[1]/@0' not in pad_keys:
                            continue
                    elif index not in verified_component_pads().get(path, ()):
                        continue
                for axis, sign in (('X', 1), ('Y', -1)):
                    if (pair := _xml_precision_pair(first, last, axis, include_zero=True)) is not None:
                        retain_length(pair, owner + '/' + axis, sign)
                if (pair := _xml_precision_pair(first, last, 'Angle')) is not None:
                    retain_angle(pair, owner+'/PadAngle')

            styles = tuple(table.get(_xml_key(row, 'Style')) for table, row in zip(catalogs, (first, last)))
            if any(style is None for style in styles):
                continue
            old_style, new_style = styles
            kind = _xml_key(old_style, 'Type')
            a, b = (style.child('MainStack') for style in styles)
            if kind != _xml_key(new_style, 'Type') or a is None or b is None:
                continue
            style_side = _xml_key(old_style, 'Side') or 'Top'
            other_side = _xml_key(new_style, 'Side') or 'Top'
            if _xml_key(a, 'Shape') != _xml_key(b, 'Shape'):
                if native_input and not is_pad and version == '4.3.0.5' and style_side == other_side:
                    retain_lengths_with_empty_shape(owner, old_style, new_style, a, b)
                continue
            equivalent_side = is_pad and equivalent_standalone_pad_style_side(first, last, old_style, new_style)
            if not equivalent_side and style_side != other_side:
                # The ELIXML pad comparison above also proves compacted keys.
                if (native_input and is_pad and (same_key or format == 'elixml') and version == '4.3.0.5'
                        and reflected_surface_terminals(first, last, old_style, new_style, allow_polygon=format == 'elixml')):
                    side = _xml_key(first, 'Side')
                    x_sign = 1 if side == style_side else -1
                    saved_x_sign = 1 if side == other_side else -1
                    retain_terminals(owner, old_style, new_style, x_sign, saved_x_sign=saved_x_sign)
                    retain_stack_size(a, b, owner, '_New')
                    retain_drill_defaults(owner, old_style, new_style)
                    retain_stack_corner(owner, a, b, '_New')
                elif (native_input and not is_pad and format == 'elixml' and version in _LEGACY_FOOTPRINT_XML_PROFILES
                        and {style_side, other_side} == {'Top', 'Bottom'} and kind == 'Through'
                        and _xml_key(a, 'Shape') == 'Obround'
                        and all((_xml_key(style, 'HoleType') or 'Round') == 'Round' for style in styles)):
                    # These local lengths are independent of the legacy default's side.
                    retain_stack_size(a, b, owner, '')
                    if (pair := _xml_precision_pair(old_style, new_style, 'Hole')) is not None:
                        retain_length(pair, owner+'/PadHole')
                continue
            reflect = is_pad and not equivalent_side and (_xml_key(first, 'Side') or style_side) != style_side
            x_sign = -1 if reflect else 1
            retain_terminals(owner, old_style, new_style, x_sign)
            retain_mask(owner, old_style, new_style, x_sign)
            suffix = '_New' if is_pad else ''
            explicit_polygon = (is_pad and _xml_key(a, 'Shape') == 'Polygon'
                                and all(len(_xml_contour_vertices(stack) or ()) >= 3 for stack in (a, b)))
            if explicit_polygon and path in extents:
                # The copper envelope uses the explicit contour. Stored dimensions
                # still keep their own comparison, including changes to shared styles.
                polygon_dimensions.update(owner + '/Pad' + axis + suffix for axis in ('Width', 'Height'))
            retain_stack_size(a, b, owner, suffix)
            fiducial = kind == 'Surface' and _xml_key(a, 'Shape') == 'Fiducial'
            if fiducial:
                retain_derived_diameter(owner+'/PadWidth'+suffix, owner+'/PadHeight'+suffix, a, b, 'Height')
            retain_drill(owner, old_style, new_style, fiducial=fiducial)
            if native_input and (version == '4.3.0.5' or (
                    (format, version) == ('libxml', '5.3.5.1') and _xml_key(a, 'Shape') == 'Rectangle')):
                retain_stack_corner(owner, a, b, suffix)
            if explicit_polygon or _xml_key(a, 'Corner') == _xml_key(b, 'Corner'):
                for axis, sign in (('X', x_sign), ('Y', -1)):
                    if (pair := _xml_precision_pair(a, b, axis+'Off')) is not None:
                        retain_length(pair, owner+'/PadShape_'+axis, sign)
                table = owner + ('/PadPoints_New[1]' if is_pad else '/PadPoints[1]')
                matched = retain_points(table, a, b, x_sign, verify=explicit_polygon)
                if matched and explicit_polygon and native_input and (format, version) == ('libxml', '4.3.0.5'):
                    retain_polygon_corner(owner, a, b, table, x_sign)

    if legacy_frame_rows:
        # A declaration shared on disk needs the native frame of every owner.
        owners = tuple(defaultdict(set) for _ in patterns)
        for table, by_declaration in zip(patterns, owners, strict=True):
            for path, pattern in table.items():
                by_declaration[pattern.path].add(path)
        for (old, new, field), verified in legacy_frame_rows.items():
            if verified == owners[0][old] == owners[1][new]:
                syntax[field] = _LIBRARY_XML_LEGACY_BINARY_FRAME

    if format == 'elixml':
        components = tuple(tree.select('/Library/Components/Component') for tree in (before, after))
        for a, b in zip(*components):
            old, new = (row.children('Part') for row in (a, b))
            if (a.path != b.path or not old or len(old) != len(new)
                    or not (name := old[0].scalar('Name')) or name != new[0].scalar('Name')):
                continue
            for ordinal, (first, last) in enumerate(zip(old, new), 1):
                path = a.path+f'/Parts[1]/Part[{ordinal}]'
                if (first.scalar('PartName') == last.scalar('PartName')
                        and all(_xml_key(first, key) == _xml_key(last, key) for key in ('PartType', 'Type'))
                        and (_xml_key(first, 'RefDes') == _xml_key(last, 'RefDes')
                             or path+'/SymbolRefDes' in retained_secondary_prefixes)):
                    retain_drawings(path, first, last)
                    retain_symbol_pins(path, a.path, first, last)
                    retain_origin(path, first, last, symbol=True)
                    retain_extents(path, first, last)
    terminals, terminal_syntax = _shared_terminal_contours(terminal_uses, terminal_changes, left, right, input_delta, units)
    model.update(terminals)
    syntax.update(terminal_syntax)
    model.update(_legacy_xml_reference_corner_membership(before, after, left, right, input_delta, syntax, measured=model))
    if extents:
        # XML computes extents from the loaded body. Each changed constituent
        # needs proof before using the emitted extent as evidence.
        rounded, unresolved, separate = set(), set(), set()
        inactive = {_STANDALONE_INACTIVE_CONTOUR, _STANDALONE_INACTIVE_DRILL, _STANDALONE_POLYGON_CORNER,
                    _STANDALONE_INACTIVE_CORNER,
                    _STANDALONE_DRILL_DEFAULTS, _STANDALONE_INACTIVE_PASTE, *_STANDALONE_SHARED_TERMINALS,
                    ELIXML_ROUND_TERMINAL_OUTLINE,
                    _LIBRARY_XML_TERMINAL_ANGLE, _LEGACY_XML_ROUND_DRILL_MEMBERSHIP, _LEGACY_XML_SURFACE_DRILL_MEMBERSHIP,
                    _LEGACY_XML_CORNER_MEMBERSHIP,
                    'libxml-legacy-default-membership', 'elixml-legacy-default-membership'}
        for field in left.keys() | right.keys():
            symbol = _STANDALONE_SYMBOL_BODY.match(field)
            match = symbol or _STANDALONE_BODY.match(field)
            if match is None or match['owner'] not in extents or left.get(field) == right.get(field):
                continue
            drawings = _STANDALONE_SYMBOL_MEMBER if symbol else _STANDALONE_DRAWING
            if (member := drawings.match(field)) and member[0] in text_without_body_bounds:
                continue
            if field in polygon_dimensions:
                continue
            if field in independent_terminal_widths:
                # The terminal width remains an independent comparison.
                separate.add(match['owner'])
                continue
            if model.get(field) in (rule, _STANDALONE_CORNER_PRECISION,
                                    _LIBRARY_XML_CENTERED_FRAME, _LIBRARY_XML_LEGACY_DRAWING_FRAME,
                                    _LIBRARY_XML_SAVED_FRAME, _LIBRARY_XML_LEGACY_BINARY_FRAME):
                if symbol is None or field.endswith(('/X', '/Y')):
                    rounded.add(match['owner'])
            elif (model.get(field) or style_rules.get(field)) not in inactive:
                unresolved.add(match['owner'])
        for path in rounded - unresolved:
            for field in extents[path]:
                if path in separate and field not in printed_extents:
                    continue
                if path in patterns[0]:
                    pair = extent_bounds.get(path)
                    axis = field.rsplit('/', 1)[1].lower()
                    if pair is None or tuple(getattr(box, axis) for box in pair) != (left[field][2], right[field][2]):
                        continue
                model[field] = 'standalone-xml-derived-extent'
    return model, syntax


def _verified_inactive_drill(old_style, new_style, field, old_fact, new_fact, input_fact, units, *, surface_default=0):
    if old_style is None or new_style is None:
        return None
    attribute = _XML_DRILL_FIELDS[field]
    saved = _xml_attribute(new_style, attribute)
    if saved is None or _xml_attribute(old_style, attribute) is not None:
        return None
    old_type, new_type = (_xml_key(style, 'Type') for style in (old_style, new_style))
    if old_type != new_type:
        return None
    if old_type == 'Surface' and _xml_key(old_style, 'Hole') is None and _xml_key(old_style, 'HoleType') is None:
        expected = surface_default
    elif (old_type == 'Through' and field == 'PadHoleH'
          and all(_xml_key(style, 'HoleType') in (None, 'Round') for style in (old_style, new_style))
          and (diameter := _xml_key(old_style, 'Hole')) is not None):
        expected = units.to_shared(diameter)
    else:
        return None
    if field == 'PadHoleType':
        return saved if (old_fact == ('integer', '', 0) and input_fact == new_fact == ('integer', '', 1)
                         and saved.values == ('Obround',)) else None
    length = ('number', 'shared length')
    if old_fact != (*length, expected) or input_fact[:2] != length or new_fact[:2] != length:
        return None
    authored = input_fact[2]
    display = units.from_shared(authored)
    # The pad-style reader restores the exact unset marker from its unit spelling.
    reopened = authored if authored == -1 else units.to_shared(display)
    return saved if _number_equals(saved.values[0], display) and new_fact[2] == reopened else None


def _pcb_xml_printed_positive_length(old, new, units, path, left, right, input_delta, *, places=4):
    if old is None or new is None or not _xml_measured_rounding(old, new, places) or new.values[0] <= 0:
        return None
    source, output = input_delta
    length = ('number', 'shared length')
    expected, saved = ((*length, units.to_shared(float(row.values[0]))) for row in (old, new))
    authored = source.get(path, None if path in output else saved)
    # A different display spelling can decode to the same diameter. The
    # model comparison leaves this field out when both reads agree.
    if expected == saved:
        measured = path not in left and path not in right
    else:
        measured = (left.get(path), right.get(path)) == (expected, saved)
    if (not measured or authored is None
            or authored[:2] != length or units.from_shared(authored[2]) != float(new.values[0])):
        return None
    return new


def _pcb_xml_rounded_drill(old_style, new_style, units, path, left, right, input_delta, *, places):
    if any(_xml_key(style, 'Type') != 'Through' or _xml_key(style, 'HoleType') not in (None, 'Round')
           for style in (old_style, new_style)):
        return None
    old, new = (_xml_attribute(style, 'Hole') for style in (old_style, new_style))
    return _pcb_xml_printed_positive_length(old, new, units, path, left, right, input_delta, places=places)


def _pcb_xml_obround_drill_print(old_style, new_style, units, owner, left, right, input_delta, *, places):
    verified = {}
    for field in ('PadHole', 'PadHoleH'):
        proof = reference_xml_retained_length(old_style, new_style, _XML_DRILL_FIELDS[field], 1, owner,
                                              units, places, left, right, input_delta, model_field=field,
                                              positive=True, allow_equal=True)
        if proof is None:
            return {}
        path, wire, changed = proof
        if changed:
            verified[path] = wire
    return verified


def _pcb_xml_pad_owner_unchanged(path, match, left, right, input_delta, *, template_name=True):
    pattern = path.rsplit('/', 1)[0].split('/Pads[1]/', 1)[0]
    placement = pattern.rsplit('/', 1)[0]
    pattern_identity = ('@record', 'Name') if template_name else ('@record',)
    if match['pad'] is None:
        pattern_identity += ('Type', 'PadShape', 'SurfacePad')
    if not _pcb_owner_unchanged(left, right, input_delta, pattern, pattern_identity):
        return False
    if match['placed'] is not None:
        fields = ('@record', 'RefDes', 'Name', 'BottomSide')
        if match['pad'] is None:
            fields += ('HiddenId',)
        return _pcb_owner_unchanged(left, right, input_delta, placement, fields)
    return _pcb_owner_unchanged(left, right, input_delta, placement+'/Part[1]', ('@record', 'Name', 'PartName', 'PartType'))


def _pcb_xml_style_field_address(old_style, new_style, field):
    previous = old_style.path+field.removeprefix(new_style.path)
    if _xml_key(old_style, 'Name') == _xml_key(new_style, 'Name'):
        return _xml_wire_pair(previous, field)
    # A same-position rename still needs independent style-table alignment.
    return previous, field


def _pcb_xml_pad_dimensions(before, after, left, right, input_delta, *, native_input, verified_labels, verified_templates):
    """Follow each pad's style and verify dimensions against the input."""
    unit = before.metadata.get('units')
    if unit is None or unit != after.metadata.get('units'):
        return {}, {}
    profile, saved_profile = (tree.metadata.get('source_version') for tree in (before, after))
    profile = profile if native_input and profile == saved_profile else None
    legacy_print = profile == '4.3.0.5' and unit in ('mm', 'mil')
    round_places = _PCB_XML_DRILL_PRINT_PLACES.get(profile, {}).get(unit)
    slot_places = round_places if profile in ('4.3.0.5', '5.3.5.1') else None
    candidates = [(path, match) for path in left.keys() & right.keys()
                  if (match := _PCB_XML_PAD_DIMENSION.fullmatch(path)) is not None
                  and (match['field'] not in _PCB_XML_STACK_DIMENSIONS or legacy_print)]
    if not candidates:
        return {}, {}
    patterns = _pcb_xml_patterns(before), _pcb_xml_patterns(after)
    tables = tuple(_xml_pad_styles(tree, '/Source/Library/Library') for tree in (before, after))
    units = LengthUnits(unit)
    source, output = input_delta
    model, syntax = {}, {}
    for path, match in candidates:
        owner = path.rsplit('/', 1)[0]
        attribute = _PCB_XML_STACK_DIMENSIONS.get(match['field'])
        if match['pad'] is not None:
            inherited_note = verified_labels.get(owner+'/Name') == _PCB_XML_CACHED_PAD_NOTE
            if (not _same_pcb_pad(path, left, right, ignore=('Name',) if inherited_note else ())
                    or not _same_pcb_pad(path, source, output)):
                continue
            pair = _pcb_xml_pad_pair(match, patterns)
            if pair is None:
                continue
            selectors = pair[:2]
            first, last = (_xml_pad_label(pad, 'Number') for pad in selectors)
            if first is None or last is None or first[1] != last[1]:
                continue
            if inherited_note and (not _pcb_xml_pad_owner_unchanged(path, match, left, right, input_delta)
                                   or any(_xml_key(selectors[0], key) != _xml_key(selectors[1], key)
                                          for key in ('Group', 'Side'))):
                continue
        else:
            pair = _pcb_xml_pattern_pair(match, patterns)
            name = owner+'/Name'
            if pair is None or (left.get(name) != right.get(name)
                                and verified_templates.get(name) != _PCB_XML_TEMPLATE_NAME_RULE):
                continue
            selectors = tuple(pattern.child('DefPad') for pattern in pair[:2])
        if any(selector is None for selector in selectors):
            continue
        old_style, new_style = (table.get(_xml_key(selector, 'Style')) for table, selector in zip(tables, selectors))
        if old_style is None or new_style is None:
            continue
        if any(style.parent.parent.scalar('Units', unit) != unit for style in (old_style, new_style)):
            continue
        if attribute is not None:
            template = owner.split('/Pads[1]/', 1)[0]+'/Name'
            verify_name = verified_templates.get(template) != _PCB_XML_TEMPLATE_NAME_RULE
            if (not _pcb_xml_pad_owner_unchanged(path, match, left, right, input_delta, template_name=verify_name)
                    or _xml_key(selectors[0], 'Id') != _xml_key(selectors[1], 'Id')
                    or _xml_key(old_style, 'Type') != _xml_key(new_style, 'Type')):
                continue
            old_stack, new_stack = (style.child('MainStack') for style in (old_style, new_style))
            if old_stack is None or new_stack is None:
                continue
            shape = _xml_key(old_stack, 'Shape')
            if shape not in ('Ellipse', 'Obround', 'Rectangle') or shape != _xml_key(new_stack, 'Shape'):
                continue
            old, new = (_xml_attribute(stack, attribute) for stack in (old_stack, new_stack))
            if _pcb_xml_printed_positive_length(old, new, units, path, left, right, input_delta) is not None:
                model[path] = _PCB_XML_STACK_SIZE_PRINT
                address = _pcb_xml_style_field_address(old_style, new_style, new.path+'/@0')
                syntax[address] = _PCB_XML_STACK_SIZE_PRINT
            continue
        if _xml_key(old_style, 'Type') == 'Through':
            diameter, drill_type = owner+'/PadHole', owner+'/PadHoleType'
            if source.get(drill_type) != output.get(drill_type):
                continue
            if (slot_places is not None and match['field'] in ('PadHole', 'PadHoleH')
                    and _xml_key(new_style, 'Type') == 'Through'
                    and all(_xml_key(style, 'HoleType') == 'Obround' for style in (old_style, new_style))):
                if (_pcb_xml_pad_owner_unchanged(path, match, left, right, input_delta, template_name=False)
                        and _pcb_owner_unchanged(left, right, input_delta, owner, ('PadHoleType', 'PadAngle', 'Sided'))
                        and _xml_key(selectors[0], 'Id') == _xml_key(selectors[1], 'Id')):
                    verified = _pcb_xml_obround_drill_print(old_style, new_style, units, owner, left, right,
                                                           input_delta, places=slot_places)
                    if path in verified:
                        model[path] = _PCB_XML_OBROUND_DRILL_PRINT
                        address = _pcb_xml_style_field_address(old_style, new_style, verified[path])
                        syntax[address] = _PCB_XML_OBROUND_DRILL_PRINT
                continue
            if _xml_key(old_style, 'Hole') != _xml_key(new_style, 'Hole'):
                if (round_places is None
                        or (match['pad'] is not None and not _pcb_xml_pad_owner_unchanged(
                            path, match, left, right, input_delta, template_name=False))):
                    continue
                rounded = _pcb_xml_rounded_drill(old_style, new_style, units, diameter, left, right, input_delta,
                                                places=round_places)
                if rounded is None:
                    continue
                address = _pcb_xml_style_field_address(old_style, new_style, rounded.path+'/@0')
                syntax[address] = _PCB_XML_ROUND_DRILL_PRINT
                if path == diameter:
                    model[path] = _PCB_XML_ROUND_DRILL_PRINT
                    continue
            elif (original_diameter := source.get(diameter)) != (saved_diameter := output.get(diameter)):
                # The same printed diameter can reopen one float away from its
                # authored value. Prove the exact unit conversion before using it.
                length = ('number', 'shared length')
                if (any(fact is None or fact[:2] != length for fact in (original_diameter, saved_diameter))
                        or not _exact_xml_length(_xml_attribute(new_style, 'Hole'),
                                                 original_diameter[2], saved_diameter[2], units)):
                    continue
        authored = source.get(path, None if path in output else right[path])
        if authored is None:
            continue
        saved = _verified_inactive_drill(old_style, new_style, match['field'], left[path], right[path], authored, units)
        if saved is not None:
            model[path] = _PCB_XML_INACTIVE_DRILL
            for suffix in ('', '/@0', '/@content'):
                address = _pcb_xml_style_field_address(old_style, new_style, saved.path+suffix)
                syntax[address] = _PCB_XML_INACTIVE_DRILL
    return model, syntax


def _verified_inactive_contour(old_style, new_style, table, facts, input_delta, units,
                               shapes=('Ellipse', 'Obround', 'Rectangle', 'D-shape'), *, x_sign=1):
    if old_style is None or new_style is None:
        return None
    old_stack, new_stack = (style.child('MainStack') for style in (old_style, new_style))
    if old_stack is None or new_stack is None or old_stack.child('Points') is not None:
        return None
    shape = _xml_key(old_stack, 'Shape')
    if shape not in shapes or shape != _xml_key(new_stack, 'Shape'):
        return None
    points = new_stack.child('Points')
    if points is None or points.arguments or not (vertices := points.children()):
        return None
    source, output = input_delta
    expected = {}
    if table+'/@record' in facts:
        expected[table+'/@record'] = ('record', '', 'Points')
    for ordinal, vertex in enumerate(vertices, 1):
        axes = tuple(_xml_attribute(vertex, axis) for axis in ('X', 'Y'))
        if (vertex.kind not in ('Item', 'Point') or vertex.arguments or len(vertex.children()) != 2
                or any(axis is None for axis in axes)):
            return None
        point = f'{table}/pt[{ordinal}]'
        expected[point+'/@record'] = ('record', '', 'Point')
        for name, attr, sign in zip(('X', 'Y'), axes, (x_sign, -1)):
            path = point+'/'+name
            previous = source.get(path, None if path in output else facts.get(path))
            if previous is None or previous[:2] != ('number', 'shared length'):
                return None
            display = units.from_shared(sign * previous[2])
            if not _number_equals(attr.values[0], display):
                return None
            expected[path] = ('number', 'shared length', sign * units.to_shared(display))
    if expected != facts or any(fact[0] == 'record' and path in output and source.get(path) != fact
                                for path, fact in expected.items()):
        return None
    return points


def _added_contours(role, left, right, input_delta):
    source, output = input_delta
    blocked = {match[0].rstrip('/') for path in left.keys() | (source.keys() - output.keys())
               if (match := role.match(path)) is not None}
    contours = {}
    for path, fact in right.items():
        if (match := role.match(path)) is not None:
            table = match[0].rstrip('/')
            if table not in blocked:
                contours.setdefault(table, (match, {}))[1][path] = fact
    return contours


def _xml_subtree_rules(root, rule):
    syntax = {}
    for node in root.walk(include_self=True):
        syntax[node.path] = syntax[node.path+'/@content'] = rule
        if node.arguments:
            syntax[node.path+'/@0'] = rule
    return syntax


def _retained_contour_syntax(old_style, new_style, points, rule, *, paired=False):
    if not paired and old_style.path != new_style.path:
        # A reordered or split style still has structural changes to compare.
        return {}
    syntax = _xml_subtree_rules(points, rule)
    _, _, canonical_content = _xml_contents(old_style.child('MainStack'))
    _, _, written_content = _xml_contents(points.parent, omit_elements=('Points',))
    # MainStack attributes have their own comparisons. This fact only records
    # the content order and can change solely because the contour was retained.
    if canonical_content == written_content:
        syntax[points.parent.path+'/@content'] = rule
    return _xml_relative_style_rules(old_style, new_style, syntax)


def _dchxml_placed_patterns(document, candidates, *, include_unnamed=False):
    library = '/Source/Library/Library'
    patterns = _xml_unique_keys(document, library+'/Patterns/Pattern', 'PatternStyle')
    components = _xml_unique_keys(document, '/Source/Library/Components/Component', 'ComponentStyle')
    placements = document.select('/Source/Schematic/Components/Part')
    identities = {row.path: (row.scalar('RefDes'), row.scalar('PartName', ''), _xml_key(row, 'Sheet'))
                  for row in placements}
    counts = Counter(identities.values())
    owners = {}
    for row in placements:
        path = row.path.removeprefix('/Source[1]')
        identity = identities[row.path]
        if path not in candidates or not identity[0] or counts[identity] != 1:
            continue
        component = components.get(_xml_key(row, 'ComponentStyle'))
        variant = _xml_key(row, 'ComponentPart')
        variant = 0 if variant is None else variant
        if component is None or type(variant) is not int:
            continue
        parts = component.children('Part')
        if not 0 <= variant < len(parts):
            continue
        selected = parts[variant]
        attachment = selected.child('Pattern')
        if attachment is None and variant and not _xml_records(selected, 'InternalConnections', 'IntCon'):
            attachment = parts[0].child('Pattern')
        if attachment is None:
            continue
        pattern = patterns.get(_xml_key(attachment, 'Style'))
        if pattern is None:
            continue
        name = pattern.scalar('Name')
        if name or (include_unnamed and (entry := pattern.child('Name')) is not None and entry.values in ((), ('',))):
            owners[path] = (identity, name or ''), pattern
    return owners


def _dchxml_cached_symbols(document, candidates, *, include_unnamed=False):
    active = document.select('/Source/Schematic/DesignCache')
    if len(active) != 1 or type(count := _xml_key(active[0], 'Count')) is not int or count < 1:
        return {}
    library = '/Source/Library'
    components = document.select(library+'/Components/Component')
    if len(components) < count:
        return {}
    keys = Counter(_xml_key(row, 'ComponentStyle') for row in components)
    owners = {}
    for path in candidates:
        if (match := re.fullmatch(_DCHXML_CACHED_OWNER, path)) is None or int(match['slot']) > count:
            continue
        component = components[int(match['slot']) - 1]
        key = _xml_key(component, 'ComponentStyle')
        parts = component.children('Part')
        variant = int(match['variant']) - 1
        if not key or keys[key] != 1 or not 0 <= variant < len(parts):
            continue
        part = parts[variant]
        if include_unnamed or part.scalar('Name'):
            identity = (part.scalar('Name'), part.scalar('PartName', ''),
                        *(_xml_key(part, field) for field in ('RefDes', 'Type', 'PartType')))
            owners[path] = (count, key, identity), part
    return owners


def _dchxml_cached_patterns(document, candidates, *, include_unnamed=False, include_unnamed_symbols=False):
    symbols = _dchxml_cached_symbols(document, candidates, include_unnamed=include_unnamed_symbols)
    if not symbols:
        return {}
    patterns = _xml_unique_keys(document, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
    owners = {}
    for path, (identity, part) in symbols.items():
        attachment = part.child('Pattern')
        pattern = patterns.get(_xml_key(attachment, 'Style')) if attachment is not None else None
        if pattern is None:
            continue
        name = pattern.scalar('Name')
        if name or (include_unnamed and (entry := pattern.child('Name')) is not None and entry.values in ((), ('',))):
            owners[path] = (*identity, name or ''), pattern
    return owners


_DCHXML_GRID_PAD_AXIS = re.compile(r'Pads\[1\]/Pad\[(?P<pad>[1-9]\d*)\]/(?P<axis>[XY])')


def _dchxml_grid_attributes(earlier, saved, field):
    if field in ('Width', 'Height'):
        return _xml_attribute(earlier, field), _xml_attribute(saved, field), 1
    if field in ('OriginX', 'OriginY'):
        axis = field[-1]
        old, new = (row.child('Origin') for row in (earlier, saved))
        return _xml_attribute(old, axis), _xml_attribute(new, axis), 1 if axis == 'X' else -1
    if pad := _DCHXML_GRID_PAD_AXIS.fullmatch(field):
        # The model places a binary boundary slot before the first physical pad.
        index = int(pad['pad']) - 2
        old, new = (_xml_records(row, 'Pads', 'Pad') for row in (earlier, saved))
        if len(old) != len(new) or not 0 <= index < len(old):
            return None, None, 1
        keys = tuple(_xml_key(row, 'Id') for row in old)
        if (any(type(key) is not int or key < 0 for key in keys) or len(set(keys)) != len(keys)
                or keys != tuple(_xml_key(row, 'Id') for row in new)
                or _xml_contents(old[index], ('X', 'Y')) != _xml_contents(new[index], ('X', 'Y'))):
            return None, None, 1
        name = pad['axis']
        return _xml_attribute(old[index], name), _xml_attribute(new[index], name), 1 if name == 'X' else -1
    axis = SCHEMATIC_FOOTPRINT_VERTEX.fullmatch(field)
    if axis is None:
        return None, None, 1
    # The model has a leading non-physical boundary drawing.
    drawing, point = int(axis['shape']) - 2, int(axis['point']) - 1
    old_shapes, new_shapes = (_xml_records(row, 'Shapes', 'Shape') for row in (earlier, saved))
    if len(old_shapes) != len(new_shapes) or not 0 <= drawing < len(old_shapes):
        return None, None, 1
    a, b = old_shapes[drawing], new_shapes[drawing]
    if _xml_contents(a, omit_elements=('Points',)) != _xml_contents(b, omit_elements=('Points',)):
        return None, None, 1
    old_points, new_points = (shape.child('Points') for shape in (a, b))
    if old_points is None or new_points is None:
        return None, None, 1
    first, last = old_points.children(), new_points.children()
    if len(first) != len(last) or not 0 <= point < len(first) or first[point].kind not in ('Item', 'Point'):
        return None, None, 1
    name = axis['axis']
    return _xml_attribute(first[point], name), _xml_attribute(last[point], name), 1 if name == 'X' else -1


def dchxml_extent_display_roundoff(earlier, later, units):
    """Check adjacent binary64 extents across the display-unit conversion."""
    a, b = map(float, (earlier, later))
    if (a == b or not all(math.isfinite(value) and value > 0 for value in (a, b))
            or not _number_equals(earlier, a) or not _number_equals(later, b)):
        return False
    shared, measured = map(units.to_shared, (a, b))
    # Multiplication by the display scale need not map adjacent values to
    # adjacent values. One of the two domains must still show that adjacency.
    return math.nextafter(a, b) == b or math.nextafter(shared, measured) == measured


def dchxml_serialized_footprint_grid(before, after, proofs, *, measured_sizes=()):
    """Follow a retained footprint owner to the exact XML field proved by DCH."""
    unit = before.metadata.get('units')
    if unit is None or unit != after.metadata.get('units'):
        return {}
    candidates = defaultdict(list)
    for path, evidence in proofs.items():
        if (match := _DCHXML_FOOTPRINT_MODEL_FIELD.fullmatch(path)) is not None:
            candidates[match['placement']].append((match['field'], evidence, path in measured_sizes))
    if not candidates:
        return {}
    units = LengthUnits(unit)
    cache_owners = {path for path in candidates if '/CacheLib[1]/' in path}

    def selected_patterns(tree):
        placed = _dchxml_placed_patterns(tree, candidates)
        cached = _dchxml_cached_patterns(tree, cache_owners)
        if not cached:
            return placed, {}
        selectors = Counter(_xml_key(row, 'Style') for row in tree.select('/Source/Library/Components/Component/Part/Pattern'))
        placed_components = {_xml_key(row, 'ComponentStyle') for row in tree.select('/Source/Schematic/Components/Part')}
        by_declaration = defaultdict(set)
        excluded = set()
        for owner, (identity, pattern) in cached.items():
            _, component_key, _, _ = identity
            by_declaration[pattern.path].add(owner)
            if component_key in placed_components:
                excluded.add(pattern.path)
        cache_users = {}
        for owner, (identity, pattern) in cached.items():
            users = by_declaration[pattern.path]
            # A cache-only declaration must account for every definition
            # that selects it, including any definition unused on a sheet.
            if pattern.path not in excluded and len(users) == selectors[_xml_key(pattern, 'PatternStyle')]:
                placed[owner] = identity, pattern
                cache_users[pattern.path] = users
        return placed, cache_users

    (old, old_cache), (new, new_cache) = map(selected_patterns, (before, after))
    rules = {}
    cached_fields = defaultdict(dict)
    for path in old.keys() & new.keys():
        (a, earlier), (b, saved) = old[path], new[path]
        if a != b or earlier.path != saved.path or _xml_key(earlier, 'PatternStyle') != _xml_key(saved, 'PatternStyle'):
            continue
        if any(_xml_key(row.parent.parent, 'Units') not in (unit, None) for row in (earlier, saved)):
            continue
        origin, written_origin = (row.child('Origin') for row in (earlier, saved))
        if origin is None or written_origin is None:
            continue
        matched = {}
        for field, (rule, first, last), measured in candidates[path]:
            old_attribute, new_attribute, sign = _dchxml_grid_attributes(earlier, saved, field)
            if old_attribute is None or new_attribute is None or old_attribute.path != new_attribute.path:
                continue
            if any(attr.arguments[0].kind != 'number' or attr.arguments[0].unit for attr in (old_attribute, new_attribute)):
                continue
            values = old_attribute.values[0], new_attribute.values[0]
            if measured:
                original_size, saved_size = (units.from_shared(fact[2]) for fact in (first, last))
                if (_number_equals(values[1], saved_size) and type(values[0]) in (int, float, Decimal)
                        and (_number_equals(values[0], original_size)
                             or dchxml_extent_display_roundoff(values[0], original_size, units))):
                    matched[field] = new_attribute.path+'/@0', rule
            elif all(type(value) in (int, float, Decimal) for value in values):
                old_value, new_value = (sign * units.to_shared(value) for value in values)
                if ((old_value, new_value) == (first[2], last[2])
                        and (_DCHXML_GRID_PAD_AXIS.fullmatch(field) is None
                             or _number_equals(values[1], units.from_shared(sign * _wire_grid(first[2]))))):
                    matched[field] = new_attribute.path+'/@0', rule
        axes = tuple(field[-1] for field in ('OriginX', 'OriginY') if field in matched)
        if _xml_contents(origin, omit=axes) == _xml_contents(written_origin, omit=axes):
            if path in cache_owners:
                for wire_path, rule in matched.values():
                    cached_fields[earlier.path, wire_path][path] = rule
            else:
                rules.update(matched.values())
    for (declaration, wire_path), proved in cached_fields.items():
        users = old_cache.get(declaration)
        if users == new_cache.get(declaration) == proved.keys() and len(set(proved.values())) == 1:
            rules[wire_path] = next(iter(proved.values()))
    return rules


def _dchxml_mm_pad_axis(before, after, axis):
    old, new = (_xml_attribute(row, axis) for row in (before, after))
    if any(value is None or value.arguments[0].kind != 'number' or value.arguments[0].unit for value in (old, new)):
        return None
    a, b = old.values[0], new.values[0]
    scale = SHARED_PER_UNIT['mm']
    earlier, printed = float(a) * scale, float(b)
    reopened = printed * scale
    if not math.isfinite(earlier) or not math.isfinite(reopened) or reopened / scale != printed:
        return None
    if earlier == reopened or float(Fraction(a) * int(scale)) / scale == printed:
        return old, new
    return None


def dchxml_reference_mm_length(before, after, field, earlier, reopened, authored, *, sign=1):
    pair = _dchxml_mm_pad_axis(before, after, field)
    length = ('number', 'shared length')
    if pair is None or authored is None or authored[:2] != length:
        return None
    units = LengthUnits('mm')
    expected, actual = ((*length, sign*units.to_shared(attr.values[0])) for attr in pair)
    if (earlier == expected and reopened == actual
            and _number_equals(pair[1].values[0], units.from_shared(sign*authored[2]))):
        return pair
    return None


LEGACY_DCHXML_LENGTH_PLACES = {'mm': 4, 'mil': 4, 'inch': 6}


def reference_dchxml_length_print(before, after, attribute, sign, owner, field, authored, reopened, left, right,
                                  input_delta, units):
    """Verify a local XML length against its authored value and both readbacks."""
    tokens = tuple(_xml_attribute(row, attribute) for row in (before, after))
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in tokens):
        return None
    old, new = tokens
    path = owner+'/'+field
    length = ('number', 'shared length')
    written = (*length, reopened)
    earlier = left.get(path, written)
    if ((path in left) != (path in right) or right.get(path, written) != written
            or earlier != (*length, sign*units.to_shared(old.values[0])) or reopened != sign*units.to_shared(new.values[0])):
        return None
    if old.values == new.values and authored == reopened:
        return ''
    fact = (*length, authored)
    exact_mm = (units.units == 'mm'
                and dchxml_reference_mm_length(before, after, attribute, earlier, written, fact, sign=sign) is not None)
    places = LEGACY_DCHXML_LENGTH_PLACES[units.units]
    if (not exact_mm
            and reference_xml_retained_length(before, after, attribute, sign, owner, units, places, left, right, input_delta,
                                              model_field=field, allow_equal=True, authored=fact) is None):
        return None
    return _xml_wire_pair(old.path+'/@0', new.path+'/@0')


def _dchxml_pad_coordinates(before, after, coordinate_pair, *, angle_verified=False,
                            frame_verified=False, authored_prints=None):
    """Return verified axes and whether the full pad position is accounted for."""
    omitted = ('Style', 'X', 'Y', 'Angle') if angle_verified else ('Style', 'X', 'Y')
    if _xml_contents(before, omitted) != _xml_contents(after, omitted):
        return None
    rounded = {}
    unproved = set()
    for axis in ('X', 'Y'):
        old, new = (_xml_attribute(row, axis) for row in (before, after))
        if old is not None and new is not None and _source_atoms(old) != _source_atoms(new):
            pair = coordinate_pair(before, after, axis) if coordinate_pair is not None else None
            if pair is None and authored_prints is not None:
                pair = authored_prints.get(axis)
            if pair is None:
                unproved.add(axis)
            else:
                rounded[axis] = pair
        elif (old is None) != (new is None):
            unproved.add(axis)
    if not frame_verified and (rounded or angle_verified):
        # A rounded axis uses the matching origin axis. A contour or angle
        # comparison still requires the complete frame and both positions.
        old_pattern, new_pattern = (row.parent.parent for row in (before, after))
        first, last = (pattern.child('Origin') for pattern in (old_pattern, new_pattern))
        if first is None or last is None:
            return {}, False
        unproved.update(axis for axis in ('X', 'Y') if _xml_key(first, axis) != _xml_key(last, axis)
                        and (coordinate_pair is None or coordinate_pair(first, last, axis) is None))
        if unproved and _xml_key(old_pattern, 'Orientation') != _xml_key(new_pattern, 'Orientation'):
            return {}, False
    return {axis: pair for axis, pair in rounded.items() if axis not in unproved}, not unproved


def _dchxml_same_numbered_pad_anchor(before, after, owner, units, left, right, input_delta):
    for axis, sign in (('X', 1), ('Y', -1)):
        path = owner+'/'+axis
        raw = _xml_attribute(after, axis)
        if raw is None or raw.arguments[0].kind != 'number' or raw.arguments[0].unit:
            return False
        reopened = sign * units.to_shared(raw.values[0])
        expected = ('number', 'shared length', reopened)
        authored = input_delta[0].get(path, expected)
        if (authored[:2] != expected[:2] or input_delta[1].get(path, expected) != expected
                or reference_dchxml_length_print(before, after, axis, sign, owner, axis, authored[2], reopened,
                                                 left, right, input_delta, units) is None):
            return False
    return True


def _dchxml_drill_geometry_unchanged(earlier, saved, owner, source, output, units, *, verified_diameter=False):
    if _xml_key(earlier, 'Type') == 'Surface':
        return all(str(_xml_key(style.child('MainStack'), 'Shape')).casefold() not in ('fiducial', '20')
                   for style in (earlier, saved))
    kind, diameter = (owner+'/'+name for name in ('PadHoleType', 'PadHole'))
    if source.get(kind) != output.get(kind):
        return False
    if verified_diameter:
        return True
    old, new = (_xml_attribute(style, 'Hole') for style in (earlier, saved))
    if (old is None or new is None or _source_atoms(old) != _source_atoms(new)
            or old.arguments[0].kind != 'number' or old.arguments[0].unit):
        return False
    native, reopened = source.get(diameter), output.get(diameter)
    if native == reopened:
        return True
    length = ('number', 'shared length')
    return (native is not None and native[:2] == length
            and _number_equals(old.values[0], units.from_shared(native[2]))
            and reopened == (*length, units.to_shared(old.values[0])))


def _dchxml_pad_angle_pair(before, after, places, path, left, right, input_delta):
    if places is None or any(path in facts for facts in input_delta):
        return None
    angles = _xml_precision_pair(before, after, 'Angle', places)
    if angles is None:
        return None
    earlier, saved = (('number', 'radians', float(angle.values[0])) for angle in angles)
    return angles if (left.get(path), right.get(path)) == (earlier, saved) else None


def _dchxml_footprint_frame_matches(before, after, coordinate_pair):
    earlier, saved = (pattern.child('Origin') for pattern in (before, after))
    return (earlier is not None and saved is not None
            and _xml_key(before, 'Orientation') == _xml_key(after, 'Orientation')
            and all(_xml_key(earlier, axis) == _xml_key(saved, axis)
                    or (coordinate_pair is not None and coordinate_pair(earlier, saved, axis) is not None)
                    for axis in ('X', 'Y')))


def _dchxml_authored_axis_print(before, after, owner, axis, field, units, left, right, input_delta, *, allow_equal=False):
    sign = 1 if axis == 'X' else -1
    places = LEGACY_DCHXML_LENGTH_PLACES[units.units]
    if reference_xml_retained_length(before, after, axis, sign, owner, units, places, left, right, input_delta,
                                     model_field=field, allow_equal=allow_equal) is not None:
        return _xml_attribute(before, axis), _xml_attribute(after, axis)
    return None


def _dchxml_pad_length_tokens(before, after, attribute, sign, owner, field, units, left, right, input_delta,
                              *, positive=False):
    path = owner+'/'+field
    source, output = input_delta
    if units.units == 'mm':
        authored = source.get(path, None if path in output else right.get(path))
        return dchxml_reference_mm_length(before, after, attribute, left.get(path), right.get(path), authored, sign=sign)
    if reference_xml_retained_length(before, after, attribute, sign, owner, units, LEGACY_DCHXML_LENGTH_PLACES[units.units],
                                     left, right, input_delta, model_field=field, positive=positive) is not None:
        return _xml_attribute(before, attribute), _xml_attribute(after, attribute)
    return None


def _dchxml_same_cached_pad_print(before, after, owner, axis, units, left, right, input_delta):
    """Verify a source-to-XML change when both XML references print the same axis."""
    first, last = (_xml_attribute(row, axis) for row in (before, after))
    if first is None or last is None or first.values != last.values:
        return False
    sign = 1 if axis == 'X' else -1
    path = owner+'/'+axis
    original, written = (facts.get(path) for facts in input_delta)
    length = ('number', 'shared length')
    return (original is not None and written is not None and original[:2] == written[:2] == length
            and reference_dchxml_length_print(before, after, axis, sign, owner, axis, original[2], written[2],
                                              left, right, input_delta, units) is not None)


def _dchxml_authored_footprint_frame(before, after, owner, units, left, right, input_delta):
    """Verify the frame of a footprint whose legacy XML rounds local points."""
    first, last = (pattern.child('Origin') for pattern in (before, after))
    source, output = input_delta
    turn = owner+'/PatternOrientation'
    if (first is None or last is None or _xml_key(before, 'Orientation') != _xml_key(after, 'Orientation')
            or left.get(turn) != right.get(turn) or source.get(turn) != output.get(turn)):
        return None
    checked = {}
    for axis in ('X', 'Y'):
        field = 'Origin'+axis
        path = owner+'/'+field
        if (_xml_key(first, axis) == _xml_key(last, axis) and left.get(path) == right.get(path)
                and source.get(path) == output.get(path)):
            continue
        pair = None
        if units.units == 'mm':
            authored = source.get(path, None if path in output else right.get(path))
            pair = dchxml_reference_mm_length(first, last, axis, left.get(path), right.get(path), authored,
                                              sign=1 if axis == 'X' else -1)
        if pair is None:
            pair = _dchxml_authored_axis_print(first, last, owner, axis, field, units, left, right, input_delta,
                                               allow_equal=True)
        if pair is None:
            return None
        if _source_atoms(pair[0]) != _source_atoms(pair[1]):
            checked[path] = pair
    return checked


def _dchxml_terminal_lengths(earlier, saved, owner, candidates, units, left, right, input_delta):
    """Check the authored units on each terminal in the same pad stack position."""
    before, after = (_xml_records(row, 'Terminals', 'Terminal') for row in (earlier, saved))
    if len(before) != len(after):
        return
    source, output = input_delta
    measures = tuple(name for name, _ in _DCHXML_TERMINAL_LENGTHS.values())
    for ordinal, fields in candidates.items():
        if ordinal > len(before):
            continue
        a, b = before[ordinal-1], after[ordinal-1]
        position = f'{owner}/PadTerminal[{ordinal}]'
        identity = (f'{position}/{name}' for name in ('@record', 'Type', 'Angle', 'ShapeCorner'))
        if (_xml_contents(a, measures) != _xml_contents(b, measures)
                or any(left.get(p) != right.get(p) or source.get(p) != output.get(p) for p in identity)):
            continue
        matched = {}
        anchored = True
        for field, (attribute, sign) in _DCHXML_TERMINAL_LENGTHS.items():
            path = f'{position}/{field}'
            if field in fields and (pair := _dchxml_pad_length_tokens(
                    a, b, attribute, sign, position, field, units, left, right, input_delta)) is not None:
                matched[path] = pair
            elif field in ('X', 'Y'):
                if left.get(path) != right.get(path) or source.get(path) != output.get(path):
                    anchored = False
                elif _xml_key(a, attribute) != _xml_key(b, attribute):
                    # Different text can decode to the same unchanged anchor.
                    pair = (_dchxml_mm_pad_axis(a, b, attribute) if units.units == 'mm'
                            else _dchxml_pad_length_tokens(a, b, attribute, sign, position, field, units,
                                                          left, right, input_delta))
                    if pair is None or units.to_shared(pair[0].values[0]) != units.to_shared(pair[1].values[0]):
                        anchored = False
                    else:
                        matched[path] = pair
        if anchored:
            yield from matched.items()


def _dchxml_paste_lengths(earlier, saved, owner, candidates, units, left, right, input_delta):
    """Verify local paste measurements on the same saved pad style and side."""
    masks = tuple(style.children('MaskPaste') for style in (earlier, saved))
    if any(len(rows) != 1 for rows in masks):
        return
    (old,), (new,) = masks
    if any(_xml_key(old, field) != _xml_key(new, field)
           for field in ('TopMask', 'BotMask', 'TopPaste', 'BotPaste', 'Segment_Percent')):
        return
    places = LEGACY_DCHXML_LENGTH_PLACES[units.units]
    for attribute, field in _XML_PASTE_DIMENSIONS.items():
        path = owner+'/'+field
        if path in candidates and reference_xml_retained_length(
                old, new, attribute, 1, owner, units, places, left, right, input_delta, model_field=field):
            yield path, (_xml_attribute(old, attribute), _xml_attribute(new, attribute))

    fields = ('X1', 'Y1', 'X2', 'Y2')
    for side in ('Top', 'Bot'):
        if _xml_key(old, side+'Paste') != 'Segments':
            continue
        first, last = (_xml_records(row, side+'Segments', 'Item') for row in (old, new))
        if len(first) != len(last):
            continue
        for index, (a, b) in enumerate(zip(first, last, strict=True), 1):
            if _xml_contents(a, fields) != _xml_contents(b, fields):
                continue
            segment = f'{owner}/PadMask_{side}Segments[1]/pt[{index}]'
            for axis in fields:
                path = segment+'/'+axis
                if path in candidates and reference_xml_retained_length(
                        a, b, axis, -1 if axis[0] == 'Y' else 1, segment, units, places, left, right, input_delta):
                    yield path, (_xml_attribute(a, axis), _xml_attribute(b, axis))


def dchxml_footprint_pad_projection(before, after, left, right, input_delta, *, native_input=False, cached_aligned=False):
    """Compare the physical styles selected by each matched schematic footprint."""
    unit = before.metadata.get('units')
    version = before.metadata.get('source_version')
    if (unit is None or unit != after.metadata.get('units') or version not in ('4.3.0.5', '5.3.5.1')
            or version != after.metadata.get('source_version')):
        return {}, {}
    contours = _added_contours(_DCHXML_PLACED_CONTOUR, left, right, input_delta)
    cached = native_input and cached_aligned and version == '4.3.0.5'
    if cached:
        contours.update(_added_contours(_DCHXML_CACHED_CONTOUR, left, right, input_delta))
    pads = {match['owner']: match for match, _ in contours.values()}
    places = _DCHXML_PAD_DECIMAL_PLACES.get(unit)
    coordinate_pair = partial(_xml_precision_pair, places=places) if places is not None else None
    coordinate_rule = _DCHXML_PAD_PRECISION
    if unit == 'mm' and version == '4.3.0.5':
        coordinate_pair = _dchxml_mm_pad_axis
        coordinate_rule = _DCHXML_PAD_SCALE
    legacy_dimensions = native_input and version == '4.3.0.5' and unit in LEGACY_DCHXML_LENGTH_PLACES
    angle_places = LEGACY_DCHXML_LENGTH_PLACES[unit] if legacy_dimensions else None
    copper_scale = legacy_dimensions and unit == 'mm'
    drills, sizes = defaultdict(list), defaultdict(list)
    terminals = defaultdict(lambda: defaultdict(set))
    paste = defaultdict(set)
    frame_candidates = set()
    position_fields = ('X', 'Y') if coordinate_pair is not None else ()
    if angle_places is not None:
        position_fields += ('PadAngle',)
    size_fields = ('PadWidth', 'PadHeight', 'PadWidth_New', 'PadHeight_New') if legacy_dimensions else ()
    for path in left.keys() & right.keys():
        if legacy_dimensions and (frame_match := _DCHXML_FOOTPRINT_ORIGIN_FIELD.fullmatch(path)) is not None:
            if frame_match['slot'] is None or cached:
                frame_candidates.add(frame_match['placement'])
            continue
        match = _DCHXML_FOOTPRINT_STYLE_FIELD.fullmatch(path)
        if match is None or (match['slot'] is not None and not cached):
            continue
        field = match['field']
        if match['terminal'] is not None:
            if legacy_dimensions:
                pads.setdefault(match['owner'], match)
                terminals[match['owner']][int(match['terminal'])].add(match['terminal_field'])
        elif field in _XML_DRILL_FIELDS:
            pads.setdefault(match['owner'], match)
            drills[match['owner']].append((path, field))
        elif field in size_fields:
            pads.setdefault(match['owner'], match)
            sizes[match['owner']].append((path, 'Width' if 'Width' in field else 'Height'))
        elif legacy_dimensions and (match['segment'] is not None or field in _XML_PASTE_DIMENSIONS.values()):
            pads.setdefault(match['owner'], match)
            paste[match['owner']].add(path)
        elif match['pad'] is not None and field in position_fields and (match['slot'] is None or legacy_dimensions):
            pads.setdefault(match['owner'], match)
    if not pads and not frame_candidates:
        return {}, {}
    units = LengthUnits(unit)
    candidates = {match['placement'] for match in pads.values()} | frame_candidates
    old, new = ((_dchxml_placed_patterns(tree, candidates), _xml_pad_styles(tree, '/Source/Library/Library'))
                for tree in (before, after))
    if cached:
        for tree, (patterns, _) in ((before, old), (after, new)):
            patterns.update(_dchxml_cached_patterns(tree, candidates - patterns.keys()))
    pairs, frames = {}, set()
    model, syntax = {}, {}
    for path in old[0].keys() & new[0].keys():
        (a, old_pattern), (b, new_pattern) = old[0][path], new[0][path]
        if a != b:
            continue
        if legacy_dimensions and (copper_scale or all(
                _xml_key(pattern.parent.parent, 'Units') == unit for pattern in (old_pattern, new_pattern))):
            frame = _dchxml_authored_footprint_frame(old_pattern, new_pattern, path+'/Pattern[1]', units, left, right, input_delta)
            if frame is not None:
                frames.add(path)
                rule = DCHXML_ORIGIN_MM_PRECISION if copper_scale else DCHXML_ORIGIN_UNIT_PRECISION
                for field, (canonical, generated) in frame.items():
                    if field in left:
                        model[field] = rule
                    syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = rule
        first, last = (_xml_records(pattern, 'Pads', 'Pad') for pattern in (old_pattern, new_pattern))
        labels = tuple(pad.scalar('Number') for pad in first)
        if labels == tuple(pad.scalar('Number') for pad in last):
            counts = Counter(labels)
            same_keys = False
            distinct_anchors = set()
            if cached and any(count > 1 for count in counts.values()):
                ids = tuple(_xml_key(pad, 'Id') for pad in first)
                same_keys = (all(type(key) is int and key > 0 for key in ids) and len(ids) == len(set(ids))
                             and ids == tuple(_xml_key(pad, 'Id') for pad in last))
                if same_keys:
                    old_positions, new_positions = (
                        [(pad.scalar('Number'), _xml_key(pad, 'X'), _xml_key(pad, 'Y')) for pad in rows]
                        for rows in (first, last))
                    old_counts, new_counts = Counter(old_positions), Counter(new_positions)
                    distinct_anchors = {i for i, (a, b) in enumerate(zip(old_positions, new_positions, strict=True))
                                        if old_counts[a] == new_counts[b] == 1}
            pairs[path] = old_pattern, new_pattern, first, last, counts, same_keys, distinct_anchors
    source, output = input_delta

    def account_inactive_drills(earlier, saved, owner, candidates, position_verified, *, verified_diameter=False):
        if not candidates or not _dchxml_drill_geometry_unchanged(earlier, saved, owner, source, output, units,
                                                                   verified_diameter=verified_diameter):
            return
        for path, field in candidates:
            # The unused round height is independent of pad position once the pad is matched.
            if not position_verified and (field != 'PadHoleH' or _xml_key(earlier, 'Type') != 'Through'):
                continue
            authored = source.get(path, None if path in output else right[path])
            if authored is None:
                continue
            attribute = _verified_inactive_drill(
                earlier, saved, field, left[path], right[path], authored, units, surface_default=-1)
            if attribute is not None:
                model[path] = _DCHXML_INACTIVE_DRILL
                earlier_path = earlier.path+attribute.path[len(saved.path):]
                for suffix in ('', '/@0', '/@content'):
                    syntax[_xml_wire_pair(earlier_path+suffix, attribute.path+suffix)] = _DCHXML_INACTIVE_DRILL

    for owner, match in pads.items():
        placement = match['placement']
        if placement not in pairs:
            continue
        old_pattern, new_pattern, first, last, labels, same_keys, distinct_anchors = pairs[placement]
        cached_owner = placement.startswith('/Schematic[1]/CacheLib[1]/')
        frame_verified = placement in frames
        identity = [placement+'/Pattern[1]/Name']
        if cached_owner:
            identity.extend(placement+'/Part[1]/'+field for field in ('Name', 'PartName', 'RefDes', 'Type', 'PartType'))
            if not frame_verified:
                if not _dchxml_footprint_frame_matches(old_pattern, new_pattern, coordinate_pair):
                    continue
                frame = (placement+'/Pattern[1]/'+field for field in ('OriginX', 'OriginY', 'PatternOrientation'))
                if any(source.get(path) != output.get(path) for path in frame):
                    continue
        else:
            identity.append(placement+'/RefDes')
        angle_path = owner+'/PadAngle'
        angles = None
        cached_axes = {}
        authored_prints = {}
        repeated_number = False
        inactive_height = owner+'/PadHoleH', 'PadHoleH'
        if match['pad'] is None:
            a, b = (pattern.child('DefPad') for pattern in (old_pattern, new_pattern))
            if a is None or b is None:
                continue
            rounded = {}
            position_verified = True
            identity.extend(owner+'/'+field for field in ('SurfacePad', 'PadShape', 'PadShape_New'))
        else:
            index = int(match['pad']) - 2  # XML starts after the model's leading reserved pad.
            if not 0 <= index < len(first):
                continue
            a, b = first[index], last[index]
            if not (label := a.scalar('Number')):
                continue
            repeated_number = labels[label] != 1
            if repeated_number and (not cached_owner or not same_keys):
                continue
            if not cached_owner or legacy_dimensions:
                angles = _dchxml_pad_angle_pair(a, b, angle_places, angle_path, left, right, input_delta)
            if frame_verified:
                for axis in ('X', 'Y'):
                    if owner+'/'+axis in left and coordinate_pair(a, b, axis) is None:
                        pair = _dchxml_authored_axis_print(a, b, owner, axis, axis, units, left, right, input_delta)
                        if pair is not None:
                            authored_prints[axis] = pair
            coordinates = _dchxml_pad_coordinates(a, b, coordinate_pair, angle_verified=angles is not None,
                                                  frame_verified=frame_verified, authored_prints=authored_prints)
            if coordinates is None:
                continue
            rounded, position_verified = coordinates
            if cached_owner:
                # The saved cache is compared in active-link order. Verify a
                # changed coordinate against the corresponding authored pad.
                for axis in rounded if legacy_dimensions else ():
                    if axis in authored_prints:
                        cached_axes[axis] = authored_prints[axis]
                        continue
                    pair = _dchxml_pad_length_tokens(a, b, axis, 1 if axis == 'X' else -1, owner, axis, units,
                                                      left, right, input_delta)
                    if pair is not None:
                        cached_axes[axis] = pair
                unverified = {field for field in ('X', 'Y', 'PadAngle')
                              if source.get(owner+'/'+field) != output.get(owner+'/'+field) and field not in cached_axes}
                if legacy_dimensions and (frame_verified or unit != 'mm'):
                    same_print = {axis for axis in unverified & {'X', 'Y'}
                                  if _dchxml_same_cached_pad_print(a, b, owner, axis, units, left, right, input_delta)}
                    unverified.difference_update(same_print)
                if unverified:
                    continue
                if legacy_dimensions and set(cached_axes) != set(rounded):
                    position_verified = False
            identity.extend(owner+'/'+field for field in ('@record', 'StringNumber', 'SurfacePad', 'Sided', 'PadShape_New'))
        if any(left.get(p) != right.get(p) or source.get(p) != output.get(p) for p in identity):
            continue
        earlier, saved = (styles.get(_xml_key(pad, 'Style')) for pad, styles in ((a, old[1]), (b, new[1])))
        if earlier is None or saved is None or _xml_key(earlier, 'Type') != _xml_key(saved, 'Type'):
            continue
        style_side = _xml_key(earlier, 'Side') or 'Top'
        if style_side != (_xml_key(saved, 'Side') or 'Top'):
            continue
        if any(_xml_key(style.parent.parent, 'Units') not in (unit, None) for style in (earlier, saved)):
            continue
        if repeated_number:
            if not _dchxml_same_numbered_pad_anchor(a, b, owner, units, left, right, input_delta):
                continue
            if index not in distinct_anchors or not position_verified:
                if _xml_key(earlier, 'Type') == 'Through' and inactive_height in drills.get(owner, ()):
                    account_inactive_drills(earlier, saved, owner, (inactive_height,), True)
                continue
        fixed_geometry = (legacy_dimensions and position_verified and (copper_scale or frame_verified or
                          _dchxml_footprint_frame_matches(old_pattern, new_pattern, coordinate_pair)))
        if fixed_geometry and owner in paste and all(_xml_key(pad, 'Side') in (None, style_side) for pad in (a, b)):
            for path, (canonical, generated) in _dchxml_paste_lengths(
                    earlier, saved, owner, paste[owner], units, left, right, input_delta):
                model[path] = DCHXML_PASTE_PRECISION
                syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = DCHXML_PASTE_PRECISION
        if owner in sizes and (fixed_geometry or (copper_scale and not cached_owner)):
            first_stack, last_stack = (style.child('MainStack') for style in (earlier, saved))
            if first_stack is not None and last_stack is not None and _xml_key(first_stack, 'Shape') == _xml_key(last_stack, 'Shape'):
                for path, axis in sizes[owner]:
                    if pair := _dchxml_pad_length_tokens(first_stack, last_stack, axis, 1, owner,
                                                         path.rsplit('/', 1)[1], units, left, right, input_delta,
                                                         positive=True):
                        canonical, generated = pair
                        model[path] = _DCHXML_COPPER_SCALE
                        syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = _DCHXML_COPPER_SCALE
        if (owner in terminals and position_verified
                and (cached_owner or frame_verified or _dchxml_footprint_frame_matches(old_pattern, new_pattern, coordinate_pair))):
            for path, (canonical, generated) in _dchxml_terminal_lengths(
                    earlier, saved, owner, terminals[owner], units, left, right, input_delta):
                if path in left:
                    model[path] = DCHXML_TERMINAL_SCALE
                syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = DCHXML_TERMINAL_SCALE
        if position_verified and angles is not None:
            rule = _DCHXML_CACHED_PAD_ANGLE if cached_owner else _DCHXML_PAD_ANGLE_PRECISION
            model[angle_path] = rule
            canonical, generated = angles
            if cached_owner or canonical.path == generated.path:
                syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = rule
        active_drills = ()
        if owner in drills and legacy_dimensions and fixed_geometry and _xml_key(earlier, 'Type') == 'Through':
            modes = tuple(_xml_key(style, 'HoleType') for style in (earlier, saved))
            if modes == ('Round', 'Round'):
                active_drills = ('PadHole',)
            elif modes == ('Obround', 'Obround'):
                active_drills = ('PadHole', 'PadHoleH')
        for path, field in drills.get(owner, ()):
            if field not in active_drills:
                continue
            pair = _dchxml_pad_length_tokens(earlier, saved, _XML_DRILL_FIELDS[field], 1, owner, field, units,
                                             left, right, input_delta, positive=True)
            if pair is not None and all(token.values[0] > 0 for token in pair):
                model[path] = DCHXML_DRILL_DISPLAY_PRECISION
                syntax[_xml_wire_pair(*(token.path+'/@0' for token in pair))] = DCHXML_DRILL_DISPLAY_PRECISION
        verified_diameter = model.get(owner+'/PadHole') == DCHXML_DRILL_DISPLAY_PRECISION
        account_inactive_drills(earlier, saved, owner, drills.get(owner, ()), position_verified,
                                verified_diameter=verified_diameter)
        if cached_owner:
            for axis, (canonical, generated) in cached_axes.items():
                rule = (DCHXML_PAD_MM_PRECISION if axis in authored_prints and copper_scale else
                        _DCHXML_CACHED_PAD_SCALE if unit == 'mm' else _DCHXML_CACHED_PAD_PRECISION)
                model[owner+'/'+axis] = rule
                syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = rule
        else:
            for axis, (canonical, generated) in rounded.items():
                path = owner+'/'+axis
                sign = 1 if axis == 'X' else -1
                expected, actual = (('number', 'shared length', sign * units.to_shared(attr.values[0]))
                                    for attr in (canonical, generated))
                if left.get(path) == expected and right.get(path) == actual:
                    rule = DCHXML_PAD_MM_PRECISION if axis in authored_prints and copper_scale else coordinate_rule
                    model[path] = rule
                    if axis in authored_prints or canonical.path == generated.path:
                        syntax[_xml_wire_pair(canonical.path+'/@0', generated.path+'/@0')] = rule
        table = owner+'/PadPoints_New[1]'
        if not position_verified or table not in contours:
            continue
        _, facts = contours[table]
        points = _verified_inactive_contour(earlier, saved, table, facts, input_delta, units,
                                            shapes=('Ellipse', 'Obround', 'Rectangle'))
        if points is not None:
            model.update(dict.fromkeys(facts, _DCHXML_INACTIVE_CONTOUR))
            syntax.update(_retained_contour_syntax(earlier, saved, points, _DCHXML_INACTIVE_CONTOUR, paired=True))
            if version == '4.3.0.5' and match['pad'] is not None:
                flag = owner+'/Standard'
                old_default, new_default = (pattern.child('DefPad') for pattern in (old_pattern, new_pattern))
                if (old_default is not None and new_default is not None
                        and a.child('DefStyle') is None and b.child('DefStyle') is None
                        and left.get(flag) == source.get(flag) == ('boolean', '', True)
                        and right.get(flag) == output.get(flag) == ('boolean', '', False)
                        and _xml_key(old_default, 'Style') == _xml_key(a, 'Style')):
                    default = new[1].get(_xml_key(new_default, 'Style'))
                    if default is not None and _legacy_xml_default_contour_split(default, saved):
                        model[flag] = 'dchxml-legacy-default-membership'
    return model, syntax


def standalone_xml_preserved_style_options(before, after, left, right, input_delta):
    """Verify settings retained from input and omitted by the canonical editor."""
    unit = before.metadata.get('units')
    if unit is None or unit != after.metadata.get('units'):
        return {}, {}
    drills = [(path, match) for path in left.keys() & right.keys()
              if (match := _STANDALONE_DRILL.fullmatch(path)) is not None]
    contours = _added_contours(_STANDALONE_CONTOUR, left, right, input_delta)
    if not drills and not contours:
        return {}, {}
    units = LengthUnits(unit)
    patterns = {match['pattern'] for _, match in drills} | {match['pattern'] for match, _ in contours.values()}
    old_uses, new_uses = (_standalone_xml_style_uses(document, patterns) for document in (before, after))
    source, output = input_delta
    model, syntax = {}, {}

    def matched_uses(match):
        owner, pattern = match['owner'], match['pattern']
        identity = ('/@record', '/Name', '/StringNumber', '/SurfacePad', '/PadShape', '/PadShape_New')
        identities = [owner+name for name in identity] + [pattern+'/Name']
        if any(left.get(name) != right.get(name) or source.get(name) != output.get(name) for name in identities):
            return None
        key = pattern, int(match['pad'] or '0')
        return (old_uses[key], new_uses[key]) if key in old_uses and key in new_uses else None

    for path, match in drills:
        if not (uses := matched_uses(match)):
            continue
        (_, old_style), (_, new_style) = uses
        hole_type = match['owner']+'/PadHoleType'
        if (match['field'] == 'PadHoleH' and _xml_key(new_style, 'Type') == 'Through'
                and source.get(hole_type) != output.get(hole_type)):
            continue
        source_fact = source.get(path, None if path in output else right[path])
        if source_fact is None:
            continue
        saved = _verified_inactive_drill(old_style, new_style, match['field'], left[path], right[path], source_fact, units)
        if saved is None:
            continue
        rule = _STANDALONE_INACTIVE_DRILL
        model[path] = rule
        paths = (saved.path, saved.path+'/@0', saved.path+'/@content')
        syntax.update(_xml_relative_style_rules(old_style, new_style, dict.fromkeys(paths, rule)))

    for table, (match, facts) in contours.items():
        if not (uses := matched_uses(match)):
            continue
        (old_selector, old_style), (new_selector, new_style) = uses
        x_sign = 1
        if new_selector.kind == 'Pad':
            side = _xml_key(new_selector, 'Side')
            style_side = _xml_key(new_style, 'Side') or 'Top'
            if side is not None and side != style_side:
                sided = match['owner']+'/Sided'
                if ({side, style_side} != {'Top', 'Bottom'} or _xml_key(old_selector, 'Side') != side
                        or left.get(sided) != right.get(sided) or source.get(sided) != output.get(sided)):
                    continue
                x_sign = -1
        points = _verified_inactive_contour(old_style, new_style, table, facts, input_delta, units, x_sign=x_sign)
        if points is None:
            continue
        model.update(dict.fromkeys(facts, _STANDALONE_INACTIVE_CONTOUR))
        syntax.update(_retained_contour_syntax(old_style, new_style, points, _STANDALONE_INACTIVE_CONTOUR, paired=True))
    return model, syntax


def _standalone_xml_recomputed_extents(before, after, left, right, input_delta, modeled, printed, measure_generated, *,
                                       legacy_grid=None, measure_source=None):
    profile = before.metadata.get('source_format'), before.metadata.get('source_version')
    unit = before.metadata.get('units')
    legacy = (profile[0] == 'elixml' and profile[1] in ELIXML_SAVED_EXTENT_PROFILES and unit == 'inch'
              and legacy_grid is not None and measure_source is not None)
    if not legacy and profile not in {('libxml', '4.3.0.5'), ('libxml', '4.9.5.0'),
                                      ('libxml', '5.3.5.1'), ('elixml', '4.9.5.0')}:
        return {}
    if unit not in SHARED_PER_UNIT or (*profile, unit) != tuple(
            after.metadata.get(key) for key in ('source_format', 'source_version', 'units')):
        return {}

    original, written = (_standalone_xml_patterns(tree) for tree in (before, after))
    candidates = {}
    for path in original.keys() & written.keys():
        old, new = original[path], written[path]
        if ((not legacy and old.path != new.path) or not old.scalar('Name')
                or any(old.scalar(key) != new.scalar(key) for key in ('Name', 'Name_Unique'))):
            continue
        sizes = {}
        for field in ('Width', 'Height'):
            a, b = (_xml_attribute(row, field) for row in (old, new))
            if (a is not None and b is not None and a.values != b.values
                    and _xml_wire_pair(a.path+'/@0', b.path+'/@0') not in printed
                    and all(node.arguments[0].kind == 'number' and not node.arguments[0].unit
                            and node.values[0] > 0 for node in (a, b))):
                sizes[field] = a, b
        if sizes:
            candidates[path] = sizes
    if not candidates:
        return {}

    units = LengthUnits(unit)
    source, output = input_delta
    # The membership proof already matches the source flag and verifies that
    # the selected style only adds inactive vertices.
    source_projections = ({field for field, rule in modeled.items()
                           if rule in (_LIBRARY_XML_SAVED_FRAME, _LIBRARY_XML_CENTERED_FRAME,
                                       _LIBRARY_XML_LEGACY_BINARY_FRAME, _LEGACY_XML_ROUND_DRILL_MEMBERSHIP,
                                       _LEGACY_XML_SURFACE_DRILL_MEMBERSHIP,
                                       'elixml-legacy-default-membership')}
                          if legacy else ())
    blocked = set()
    for a, b, covered, unit_round_trip in ((left, right, modeled, False),
                                          (source, output, source_projections, True)):
        for field in a.keys() | b.keys():
            first, last = a.get(field), b.get(field)
            if first == last or field in covered or (match := _STANDALONE_BODY.match(field)) is None:
                continue
            if (unit_round_trip and first is not None and last is not None
                    and first[:2] == last[:2] == ('number', 'shared length')
                    and units.to_shared(units.from_shared(first[2])) == last[2]):
                continue
            blocked.add(match['owner'])

    eligible = candidates.keys() - blocked
    if not eligible:
        return {}
    saved_extents = legacy_grid()[1] if legacy else {}
    scale = Fraction(str(units.to_shared(1))) if legacy else None
    measure = measure_source if legacy else measure_generated
    rule = 'standalone-xml-legacy-saved-footprint-size' if legacy else 'standalone-xml-recomputed-footprint-size'
    rules = {}
    measured_owners = defaultdict(set)
    for path in eligible:
        if legacy and path not in saved_extents:
            continue
        try:
            bounds = measure(path)
        except (LookupError, ValueError):
            continue
        if bounds is None:
            continue
        for name, (declared, saved) in candidates[path].items():
            if legacy:
                # The older binary stores the extent in four-place shared units.
                ticks = saved_extents[path][name == 'Height']
                inches = Fraction(ticks, 10_000) / scale
                projection = round(inches / _XML_INCH_GRID) * _XML_INCH_GRID
                if ticks <= 0 or Fraction(str(declared.values[0])) != projection:
                    continue
            size = getattr(bounds, name.lower())
            if size > 0 and _number_equals(saved.values[0], units.from_shared(size)):
                field = _xml_wire_pair(declared.path+'/@0', saved.path+'/@0')
                if legacy:
                    measured_owners[declared.parent.path, saved.path, field].add(path)
                else:
                    rules[field] = rule
    if legacy:
        # A shared declaration has to be justified by every component using it.
        original_owners, written_owners = defaultdict(set), defaultdict(set)
        for records, owners in ((original, original_owners), (written, written_owners)):
            for path, footprint in records.items():
                owners[footprint.path].add(path)
        measured_destinations = defaultdict(set)
        complete_sources = {}
        for (old, saved_field, field), owners in measured_owners.items():
            if owners == original_owners[old]:
                measured_destinations[saved_field].update(owners)
                complete_sources[field] = saved_field
        return {field: rule for field, saved_field in complete_sources.items()
                if measured_destinations[saved_field] == written_owners[saved_field.rsplit('/', 1)[0]]}
    return rules


def standalone_xml_measured_save_extents(before, after, *, original=None, current=None, frames=None, coordinates=()):
    """Verify printed extents from the writer input of each standalone XML save."""
    keys = ('source_format', 'source_version', 'units')
    profile, version, unit = (before.metadata.get(key) for key in keys)
    if (profile not in ('elixml', 'libxml') or unit not in SHARED_PER_UNIT
            or (profile, version, unit) != tuple(after.metadata.get(key) for key in keys)):
        return {}
    first, last = map(_standalone_xml_patterns, (before, after))
    old_owners, new_owners = defaultdict(set), defaultdict(set)
    for patterns, owners in ((first, old_owners), (last, new_owners)):
        for owner, pattern in patterns.items():
            owners[pattern.path].add(owner)

    candidates = {}
    fields = ('Width', 'Height')
    for path in old_owners.keys() & new_owners.keys():
        owners = old_owners[path]
        if owners != new_owners[path]:
            continue
        owner = min(owners)
        a, b = first[owner], last[owner]
        sizes = {}
        for field in fields:
            old, new = (_xml_attribute(row, field) for row in (a, b))
            if old is not None and new is not None and old.values != new.values:
                sizes[field] = old, new
        if (sizes and _xml_contents(a, fields, omit_paths=coordinates)
                == _xml_contents(b, fields, omit_paths=coordinates)):
            candidates[path] = a, owners, sizes
    if not candidates:
        return {}

    units = LengthUnits(unit)
    rule = 'standalone-xml-measured-save-extent'
    owners = set().union(*(owners for _, owners, _ in candidates.values()))
    earlier, saved = (_standalone_xml_pad_styles(tree, owners) for tree in (before, after))
    rules = {}
    for pattern, owners, sizes in candidates.values():
        # A size witness requires matching selected pad styles and a body
        # whose changed coordinates have already been verified separately.
        selectors = (pattern.child('DefPad'), *_xml_records(pattern, 'Pads', 'Pad'))
        uses = [(owner, ordinal) for owner in owners for ordinal, selector in enumerate(selectors)
                if selector is not None]
        if any(use not in earlier or use not in saved or _xml_contents(earlier[use]) != _xml_contents(saved[use])
               for use in uses):
            continue
        identity = _standalone_pattern_identity(pattern)
        measurements = frames
        if measurements is None:
            paths = tuple(f'{owner}/{field}' for owner in owners for field in sizes)
            measurements = tuple(standalone_xml_frame_values(doc, paths, attached=profile == 'elixml')
                                 for doc in (original, current))
        for field, (old, new) in sizes.items():
            paths = tuple(f'{owner}/{field}' for owner in owners)
            tokens = old, new
            if not all(token.arguments[0].kind == 'number' and not token.arguments[0].unit
                       and token.values[0] > 0 for token in tokens):
                continue
            if all(saved_name == identity and _number_equals(token.values[0], units.from_shared(size))
                   for frame, token in zip(measurements, tokens, strict=True)
                   for saved_name, size in (frame.get(path, (None, 0)) for path in paths)):
                rules[new.path+'/@0'] = rule
    return rules


def _standalone_xml_recovery_switches(before, after, left, right, input_delta):
    """Verify disabled switches on an empty template omitted by the older reference."""
    format = before.metadata.get('source_format')
    if format not in ('libxml', 'elixml') or any(
           (tree.metadata.get('source_format'), tree.metadata.get('source_version')) != (format, '4.3.0.5')
           for tree in (before, after)):
        return {}, {}
    first, last = map(_standalone_xml_patterns, (before, after))
    counts = [Counter(map(_standalone_pattern_identity, rows.values())) for rows in (first, last)]
    modeled, serialized = {}, {}
    rule = f'{format}-preserved-recovery-switches'
    attachments = None
    for path in first.keys() & last.keys():
        earlier, saved = first[path], last[path]
        identity = _standalone_pattern_identity(earlier)
        if (not identity[0] or identity != _standalone_pattern_identity(saved)
                or _xml_key(earlier, 'Type') != _xml_key(saved, 'Type')):
            continue
        distinct = all(count[identity] == 1 for count in counts)
        if not distinct and format == 'libxml':
            continue
        if not (proof := retained_xml_recovery_switches(earlier, saved, path, left, right, input_delta, rule)):
            continue
        if format == 'elixml':
            owner = path.removesuffix('/Pattern[1]')
            parts = (tree.one(owner).child('Part') for tree in (before, after))
            a, b = (tuple(part.scalar(field, '') for field in ('Name', 'RefDes')) for part in parts)
            if not a[0] or a != b:
                continue
            if not distinct:
                if attachments is None:
                    attachments = {(old.path, new.path) for old, new in
                                   paired_standalone_xml_patterns(before, after, format)}
                if (earlier.path, saved.path) not in attachments:
                    continue
        model, syntax = proof
        modeled.update(model)
        serialized.update(syntax)
    return modeled, serialized


def retained_xml_recovery_switches(earlier, saved, path, left, right, input_delta, rule):
    """Verify a matched footprint's empty template and retained switch values."""
    recovery = saved.children('RecoveryCode')
    if earlier.children('RecoveryCode') or len(recovery) != 1 or recovery[0].arguments:
        return None
    recovery = recovery[0]
    fields = {child.kind: child for child in recovery.children()}
    if (not fields or len(fields) != len(recovery.children()) or fields.keys() - {'Generator', 'Model'}
            or any(_xml_attribute(recovery, key) is not value or type(value.values[0]) is not bool
                   for key, value in fields.items())):
        return None
    code = path+'/RecoveryCode'
    switches = {f'{code}_{key}' for key, value in fields.items() if value.values[0] is False}
    if not switches or any(key in facts for key in (code, *switches) for facts in input_delta):
        return None
    if code in left or code in right or any((left.get(key), right.get(key)) !=
            (('boolean', '', True), ('boolean', '', False)) for key in switches):
        return None
    approved = _xml_subtree_rules(recovery, rule)
    if _order_with_insertions(earlier, saved, approved):
        approved[saved.path+'/@content'] = rule
    return dict.fromkeys(switches, rule), _xml_relative_style_rules(earlier, saved, approved)


def standalone_xml_reference_geometry(before, after, left, right, input_delta, *, frame_origins, positioned_groups=(),
                                      measure_generated=None, native_input=False, extent_bounds=None,
                                      legacy_grid=None, measure_source=None, legacy_frames=None, source_model=None,
                                      retained_secondary_prefixes=(), symbol_extents=None, normalized_vertices=True):
    model, syntax = standalone_xml_preserved_style_options(before, after, left, right, input_delta)
    pad_keys = {}
    pad_frame_axis = (_verified_legacy_standalone_pad_frame(before, after, left, right, input_delta,
                                                           frame_origins=frame_origins, source_model=source_model)
                      if native_input else None)
    if before.metadata.get('source_format') == after.metadata.get('source_format') == 'libxml':
        grid_axis = None
        version = before.metadata.get('source_version')
        native_inches = (native_input and version in _MEASURED_FOOTPRINT_XML_PROFILES
                          and version == after.metadata.get('source_version')
                          and all(len(root := tree.select('/Library')) == 1 and _xml_key(root[0], 'Units') == 'inch'
                                  and tree.metadata.get('units') == 'inch' for tree in (before, after)))
        if native_inches:
            units = LengthUnits('inch')

            def grid_axis(first, last, old_origin, new_origin, axis):
                sign = -1 if axis == 'Y' else 1
                origin = (_xml_same_length(old_origin, new_origin, axis, (units, units))
                          or reference_xml_retained_length(old_origin, new_origin, axis, sign, new_origin.parent.path,
                                                           units, 6, left, right, input_delta,
                                                           model_field='Origin'+axis) is not None)
                return (origin and (_xml_same_length(first, last, axis, (units, units))
                                    or reference_xml_retained_length(first, last, axis, sign, last.path,
                                                                     units, 6, left, right, input_delta) is not None)
                        or (pad_frame_axis is not None and pad_frame_axis(first, last, old_origin, new_origin, axis)))

        pad_keys = libxml_serialized_pad_keys(before, after, grid_axis=grid_axis)
    model.update(_legacy_xml_reference_membership(before, after, left, right, input_delta, model, pad_keys))
    if before.metadata.get('units') != 'inch':
        model.update(_legacy_xml_reference_corner_membership(before, after, left, right, input_delta, syntax))
    measured, printed = standalone_xml_inch_precision(before, after, left, right, input_delta,
                                                      style_rules=model, pad_keys=pad_keys, frame_origins=frame_origins,
                                                      positioned_groups=positioned_groups, native_input=native_input,
                                                      extent_bounds=extent_bounds or {}, legacy_frames=legacy_frames,
                                                      source_model=source_model,
                                                      retained_secondary_prefixes=retained_secondary_prefixes,
                                                      symbol_extents=symbol_extents,
                                                      normalized_vertices=normalized_vertices, pad_frame_axis=pad_frame_axis)
    model.update(measured)
    syntax.update(pad_keys)
    syntax.update(printed)
    if native_input:
        recovered, declarations = _standalone_xml_recovery_switches(before, after, left, right, input_delta)
        model.update(recovered)
        syntax.update(declarations)
    if measure_generated is not None:
        recomputed = _standalone_xml_recomputed_extents(before, after, left, right, input_delta, model, syntax,
                                                        measure_generated, legacy_grid=legacy_grid,
                                                        measure_source=measure_source)
        for path, rule in recomputed.items():
            syntax.setdefault(path, rule)
    return model, syntax


def _exact_xml_length(token, old, saved, units, sign=1, *, power=1):
    return (token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit
            and _number_equals(token.values[0], sign*units.from_shared(old, power=power))
            and sign*units.to_shared(token.values[0], power=power) == saved
            and units.to_shared(units.from_shared(saved, power=power), power=power) == saved)


def _xml_length_reprint(before, after, value, units, sign=1):
    return (before.arguments[0].kind == 'number' and not before.arguments[0].unit
            and sign*units[0].to_shared(before.values[0]) == value
            and _exact_xml_length(after, value, value, units[1], sign))


def _initial_xml_pad_contour(stack, models, point_key, paths, units, x_sign, *, rule):
    vertices = _xml_contour_vertices(stack)
    previous, reopened = (row.select(f'{point_key}/pt') for row in models)
    if vertices is None or not len(vertices) == len(previous) == len(reopened):
        return {}
    verified = {}
    for row, point, result in zip(vertices, previous, reopened, strict=True):
        for axis, sign, token in zip(('X', 'Y'), (x_sign, -1), row, strict=True):
            if point[axis] == result[axis]:
                continue
            if not _exact_xml_length(token, point[axis], result[axis], units, sign):
                return {}
            path = result.path+'/'+axis
            if path in paths:
                verified[path] = rule
    return verified


def _initial_xml_terminal_contours(style, models, paths, units, x_sign):
    terminals = _xml_records(style, 'Terminals', 'Terminal')
    old, saved = (pad.children('PadTerminal') for pad in models)
    if not len(terminals) == len(old) == len(saved):
        return {}
    checked = {}
    for terminal, source, reopened in zip(terminals, old, saved, strict=True):
        if (not any(path.startswith(reopened.path+'/ShapePoints[1]/') for path in paths)
                or any(source[field] != reopened[field] for field in ('Type', 'Angle'))):
            continue
        if not all(_exact_xml_length(_xml_attribute(terminal, axis), source[axis], reopened[axis], units, sign)
                   for axis, sign in (('X', x_sign), ('Y', -1))):
            continue
        checked.update(_initial_xml_pad_contour(terminal, (source, reopened), 'ShapePoints', paths, units, x_sign,
                                               rule='standalone-xml-terminal-contour-units'))
    return checked


def _initial_xml_pad_style_lengths(old, saved, wire, styles, fields, left, right, units):
    """Verify unit changes against the style actually selected by each pad."""
    pads = _xml_records(wire, 'Pads', 'Pad')
    old_pads, saved_pads = (pattern.select('Pads/Pad') for pattern in (old, saved))
    if not len(pads) == len(old_pads) == len(saved_pads):
        return {}
    rules = {}
    for (owner, ordinal), paths in fields.items():
        selector = pads[ordinal-1] if ordinal else wire.child('DefPad')
        style = styles.get(_xml_key(selector, 'Style')) if selector is not None else None
        if style is None:
            continue
        stack = style.child('MainStack')
        shape = 'PadShape_New' if ordinal else 'PadShape'
        identity = ('@record', shape, 'SurfacePad', 'PadHoleType')
        if ordinal:
            identity += ('StringNumber', 'Name', 'Group', 'Sided')
            number = saved_pads[ordinal-1].get('StringNumber')
            if selector.scalar('Number', '') != number:
                continue
        if stack is None or any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in identity):
            continue
        style_side = _xml_key(style, 'Side') or 'Top'
        x_sign = -1 if ordinal and (_xml_key(selector, 'Side') or style_side) != style_side else 1
        point_key = 'PadPoints_New' if ordinal else 'PadPoints'
        models = (old_pads[ordinal-1], saved_pads[ordinal-1]) if ordinal else (old, saved)
        if any('/'+point_key+'[' in path for path in paths):
            rules.update(_initial_xml_pad_contour(stack, models, point_key, paths, units, x_sign,
                                                  rule='standalone-xml-pad-contour-units'))
        if any('/PadTerminal[' in path for path in paths):
            rules.update(_initial_xml_terminal_contours(style, models, paths, units, x_sign))
        for field in ('PadHole', 'PadHoleH'):
            path = owner+'/'+field
            if path not in paths:
                continue
            token = _xml_attribute(style, _XML_DRILL_FIELDS[field])
            if token is None and field == 'PadHoleH':
                token = _xml_attribute(style, 'Hole')
            if _exact_xml_length(token, left[path][2], right[path][2], units):
                rules[path] = 'standalone-xml-drill-units'
    return rules


def _initial_xml_centered_axis(values, tokens, units, sign, center):
    projected = {}
    for path, (authored, _) in values.items():
        token = tokens[path]
        if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                or not _number_equals(token.values[0], sign*units.from_shared(authored-center))):
            return False
        projected[path] = sign*units.to_shared(token.values[0])
    return shared_decode_shift(projected, {path: saved for path, (_, saved) in values.items()})


def _initial_xml_group_positions(before, after, wire, candidates, left, right, units):
    models = [[group for group in pattern.select('Pattern_Groups/pt') if group['Enabled']]
              for pattern in (before, after)]
    raw = [row for row in _xml_records(wire, 'Groups', 'Group') if _xml_key(row, 'Enabled') is not False]
    if any(len(groups) != len(raw) for groups in models):
        return
    for old, new, row in zip(*models, raw, strict=True):
        if old.path != new.path or not old.has('Position') or not new.has('Position'):
            continue
        member_paths = [{use.source.path for use in group.incoming() if use.name == 'Group'} for group in (old, new)]
        if member_paths[0] != member_paths[1]:
            continue
        for axis in ('X', 'Y'):
            path = old.path+'/Position.'+axis
            if path not in candidates:
                continue
            if _exact_xml_length(_xml_attribute(row, axis), left[path][2], right[path][2], units, -1 if axis == 'Y' else 1):
                rule = 'standalone-xml-group-position-units'
                yield path, rule
                view = old.path+'/'+axis
                if all(facts.get(view) == ('number', '', facts[path][2]) for facts in (left, right)):
                    yield view, rule


def _initial_xml_drawing_units(before, after, wire, paths, left, right, units):
    """Verify a drawing's units independently of other footprint members."""
    owners = {match[0] for path in paths if '/Points_New[1]/' in path and (match := _STANDALONE_DRAWING.match(path))}
    if not owners:
        return {}
    origin = wire.child('Origin')
    if origin is None:
        return {}
    axes = (('X', 1), ('Y', -1))
    for axis, sign in axes:
        field = 'Origin'+axis
        if not _exact_xml_length(_xml_attribute(origin, axis), before[field], after[field], units, sign):
            return {}
    original, written = (doc.select('Shapes/Shape') for doc in (before, after))
    printed = _xml_records(wire, 'Shapes', 'Shape')
    if len(original) != len(written) or len(original) != len(printed):
        return {}
    rules = {}
    for old, saved, raw in zip(original, written, printed, strict=True):
        owner = old.path
        if owner not in owners or owner != saved.path or not 1 <= old['Type'] <= 9 or old['Type'] == 7:
            continue
        identity = ('@record', 'Type', 'Layer', 'Group', 'Pad', 'Locked', 'AllLayers')
        if any(left.get(owner+'/'+name) != right.get(owner+'/'+name) for name in identity):
            continue
        vertices = raw.child('Points')
        if vertices is None:
            continue
        old_points, saved_points = (shape.select('Points_New/pt') for shape in (old, saved))
        raw_points = vertices.children()
        if (len(old_points) != len(raw_points) or len(saved_points) != len(raw_points)
                or any(row.kind not in ('Point', 'Item') for row in raw_points)
                or len({(row['X'], row['Y']) for row in old_points}) != len({(row['X'], row['Y']) for row in saved_points})):
            continue
        if all(_exact_xml_length(_xml_attribute(row, axis), first[axis], last[axis], units, sign)
               for first, last, row in zip(old_points, saved_points, raw_points, strict=True) for axis, sign in axes):
            for point in old_points:
                for axis, _ in axes:
                    path = point.path+'/'+axis
                    if path in paths:
                        rules[path] = 'standalone-xml-footprint-position-units'
    return rules


def standalone_xml_initial_footprint_geometry(before, after, left, right, data, *, family, format, accounted,
                                              omitted=(), drawing_lines=(), load_wire=None):
    """Verify preserved centers, coordinates and measured extents on a first XML save."""
    def omitted_line_rules(geometry=None):
        if not drawing_lines:
            return {}
        verified = accounted if geometry is None else ChainMap(geometry, accounted)
        return standalone_xml_drawing_omissions(before, after, left, right, drawing_lines, verified)

    if (not data or not hasattr(before, 'select') or not hasattr(after, 'select')
            or (units := _standalone_xml_header_units(data)) is None):
        return omitted_line_rules()
    candidates, extents, model_heights = defaultdict(set), defaultdict(dict), {}
    styles, local_lengths = defaultdict(lambda: defaultdict(set)), defaultdict(set)
    group_positions = defaultdict(set)
    for path in left.keys() & right.keys():
        a, b = left[path], right[path]
        if a == b or a[:2] != b[:2]:
            continue
        if a[:2] == ('number', 'shared length') and (match := _FOOTPRINT_FRAME_POSITION.fullmatch(path)):
            candidates[match['pattern']].add(path)
        elif a[:2] == ('number', 'shared length') and (match := _FOOTPRINT_AUTO_HEIGHT.fullmatch(path)):
            if units.to_shared(units.from_shared(a[2])) == b[2]:
                model_heights[match['pattern']] = path
        elif a[:2] == ('number', '') and (match := _FOOTPRINT_FRAME_SIZE.fullmatch(path)):
            extents[match['pattern']][match['field']] = path
        elif a[:2] == ('number', 'shared length'):
            if units.to_shared(units.from_shared(a[2])) != b[2]:
                continue
            if match := _FOOTPRINT_GROUP_POSITION.fullmatch(path):
                group_positions[match['pattern']].add(path)
            elif match := (_STANDALONE_CONTOUR.match(path) or _TERMINAL_CONTOUR.match(path) or _STANDALONE_DRILL.fullmatch(path)):
                styles[match['pattern']][match['owner'], int(match['pad'] or 0)].add(path)
            elif match := (_STANDALONE_MODEL_OFFSET.fullmatch(path) or _STANDALONE_PATTERN_SPACING.fullmatch(path)
                           or _STANDALONE_HOLE_LENGTH.fullmatch(path)):
                local_lengths[match['pattern']].add(path)
    if not candidates and not extents and not model_heights and not styles and not local_lengths and not group_positions:
        return omitted_line_rules()
    try:
        tree = (load_wire() if load_wire is not None
                else load_text_source(data, format=format, family=family, retain_source=False))
    except (KeyError, ValueError):
        return omitted_line_rules()

    patterns = _standalone_xml_patterns(tree)
    scope = '/Library/Library' if family == 'component' else '/Library'
    style_catalogue = _xml_pad_styles(tree, scope) if styles else {}
    projected = disabled_library_projection(before, omitted)
    if projected is None:
        projected = before
        frame_left, frame_right = left, right
    else:
        frame_left, frame_right = projected._comparison_delta(after)
    contexts, rules = {}, {}
    owners = candidates.keys() | extents.keys() | model_heights.keys() | styles.keys() | local_lengths.keys() | group_positions.keys()
    for owner in owners & patterns.keys():
        wire = patterns[owner]
        old, saved = (doc.one(owner) for doc in (before, after))
        if ((wire.scalar('Name') or '') != old['Name'] or any(old.get(key) != saved.get(key)
                for key in ('Name', 'Name_Unique', 'Type', 'PatternOrientation'))):
            continue
        if owner in styles:
            rules.update(_initial_xml_pad_style_lengths(old, saved, wire, style_catalogue, styles[owner], left, right, units))
        if owner in group_positions:
            rules.update(_initial_xml_group_positions(
                projected.one(owner), saved, wire, group_positions[owner], frame_left, frame_right, units))
        for field in local_lengths.get(owner, ()):
            if _STANDALONE_HOLE_LENGTH.fullmatch(field):
                continue
            axis = field[-1]
            if field.startswith(owner+'/Spacing'):
                token = _xml_attribute(wire, 'Float'+axis)
                rule = 'standalone-xml-pattern-spacing-units'
            else:
                model = wire.child('Model3D')
                offset = model.child('Offset') if model is not None else None
                token = _xml_attribute(offset, axis) if offset is not None else None
                identity = ('Type', 'Units', 'Model3DFile', 'Model3DFile_Variable')
                if any(old.one('Model3D').get(name) != saved.one('Model3D').get(name) for name in identity):
                    continue
                rule = 'standalone-xml-model-offset-units'
            if _exact_xml_length(token, left[field][2], right[field][2], units, -1 if axis == 'Y' else 1):
                rules[field] = rule
        earlier = projected.one(owner)
        paths = candidates.get(owner, ())
        rules.update(_initial_xml_drawing_units(earlier, saved, wire, paths, frame_left, frame_right, units))
        positions = _footprint_model_positions(earlier, saved, frame_left, frame_right)
        printed = _footprint_xml_positions(wire, '')
        if positions is None or printed is None:
            continue
        axes, identities = printed
        if any(frame_left.get(owner+name) != frame_right.get(owner+name) for name in identities):
            continue

        if (height := model_heights.get(owner)) and (model := wire.child('Model3D')) is not None:
            if _exact_xml_length(_xml_attribute(model, 'AutoHeight'), left[height][2], right[height][2], units):
                rules[height] = 'standalone-xml-model-height-units'
        body = None
        for axis, sign in (('X', 1), ('Y', -1)):
            values, tokens = positions[axis], axes[axis]
            if values.keys() != tokens.keys():
                continue
            members = {name for name, pair in values.items() if (path := owner+name) in paths
                       and pair == (left[path][2], right[path][2])}
            if not members:
                continue
            anchor = '/Origin'+axis
            if _exact_xml_length(tokens[anchor], *values[anchor], units, sign):
                direct = {name for name in members if _exact_xml_length(tokens[name], *values[name], units, sign)}
                rules.update((owner+name, 'standalone-xml-footprint-position-units') for name in direct)
                members -= direct
            if members:
                if body is None:
                    body = _diptrace_native._standalone_xml_footprint_bounds(old, attached=family == 'component')
                if body is not None and _initial_xml_centered_axis(values, tokens, units, sign, body.center[axis == 'Y']):
                    rules.update((owner+name, 'standalone-xml-first-footprint-frame') for name in members)
        for field in local_lengths.get(owner, ()):
            if _STANDALONE_HOLE_LENGTH.fullmatch(field):
                hole, name = field.rsplit('/', 1)
                if (left.get(field), right.get(field)) != (frame_left.get(field), frame_right.get(field)):
                    continue
                nodes = wire.select(hole[len(owner)+1:])
                if len(nodes) == 1 and _exact_xml_length(_xml_attribute(nodes[0], name), left[field][2], right[field][2], units):
                    rules[field] = 'standalone-xml-mounting-hole-units'
        if owner in extents:
            contexts[owner] = old, saved, wire

    # Confirm the inert text lines after verifying the surviving drawings.
    # The extent proof below can then check the body without those omissions.
    rules.update(omitted_line_rules(rules))
    if not contexts:
        return rules
    blocked = {match['owner'] for path in left.keys() | right.keys()
               if path not in accounted and path not in rules and left.get(path) != right.get(path)
               and (match := _STANDALONE_BODY.match(path))}
    for owner in contexts.keys() - blocked:
        old, saved, wire = contexts[owner]
        bounds = tuple(pattern_bounds(pattern) for pattern in (old, saved))
        projected = _diptrace_native._standalone_xml_footprint_bounds(old, attached=family == 'component')
        if None in bounds or projected is None:
            continue
        for name, path in extents[owner].items():
            axis = name.lower()
            measured = tuple(getattr(box, axis) for box in bounds)
            token = _xml_attribute(wire, name)
            if (measured == (left[path][2], right[path][2]) and measured[0] > 0
                    and token is not None and _number_equals(token.values[0], units.from_shared(getattr(projected, axis)))):
                rules[path] = 'standalone-xml-first-measured-footprint-size'
    return rules


def _standalone_xml_pad_pair(old, new, role):
    a, b = old.select(role), new.select(role)
    if len(a) != 1 or len(b) != 1:
        return None
    a, b = a[0], b[0]
    if any(_xml_key(a, key) != _xml_key(b, key) for key in ('Id', 'Style')):
        return None
    return (a, b) if _same_xml_grid_pad(a, b) else None


def _same_xml_grid_pad(a, b):
    if any(_xml_key(a, key) != _xml_key(b, key) for key in ('Side', 'Group')):
        return False
    if any(tuple(child.values for child in a.children(key)) != tuple(child.values for child in b.children(key))
           for key in ('Number', 'Note')):
        return False
    return True


def _standalone_xml_pad_angle_grid(a, b):
    first, saved = _xml_attribute(a, 'Angle'), _xml_attribute(b, 'Angle')
    if first is None or saved is None or first.values == saved.values:
        return None
    angle = first.values[0]
    if (type(angle) in (int, float, Decimal) and abs(angle) <= _BINARY_COORDINATE_LIMIT
            and _number_equals(saved.values[0], _binary_degree_angle(float(angle)))):
        return saved.path+'/@0'
    return None


def standalone_xml_frame_values(document, paths, *, attached):
    """Measure the exported body and origin at the checked footprint owners."""
    fields_by_owner = defaultdict(set)
    for path in paths:
        if match := _FOOTPRINT_ORIGIN.fullmatch(path) or _FOOTPRINT_FRAME_SIZE.fullmatch(path):
            fields_by_owner[match['pattern']].add(path.rsplit('/', 1)[1])
    values = {}
    for owner, fields in fields_by_owner.items():
        records = document.select(owner)
        if len(records) != 1 or records[0].type != 'Pattern':
            continue
        pattern = records[0]
        body = _diptrace_native._standalone_xml_footprint_bounds(pattern, attached=attached)
        if body is None:
            continue
        identity = pattern['Name'], pattern['Name_Unique'] or ''
        x, y = body.center
        measurements = dict(Width=body.width, Height=body.height,
                            OriginX=pattern['OriginX']-x, OriginY=y-pattern['OriginY'])
        values.update((owner+'/'+field, (identity, measurements[field])) for field in fields)
    return values


def _standalone_xml_consumers(patterns):
    owners = defaultdict(set)
    for owner, pattern in patterns.items():
        owners[pattern.path].add(owner)
    return owners


def _standalone_xml_projected_owners(before, after, owners, matches):
    if before is None or after is None:
        return ()
    original, saved = (table[row.path] for row, table in zip((before, after), owners, strict=True))
    if before.path == after.path and original == saved:
        return saved
    if matches.get(before.path) == after.path and original.issubset(saved):
        return saved
    return ()


def _standalone_xml_projected_frames(old, new, paths, units, first, repeated, *, legacy_inch_origin, matches):
    owners = tuple(map(_standalone_xml_consumers, (old, new)))
    rules = {}
    for path in paths:
        if path not in first or path not in repeated:
            continue
        owner, _, field = path.rpartition('/')
        a, b = old.get(owner), new.get(owner)
        if not (consumers := _standalone_xml_projected_owners(a, b, owners, matches)):
            continue
        identity = _standalone_pattern_identity(a)
        if not identity[0] or identity != _standalone_pattern_identity(b) or _xml_key(a, 'Type') != _xml_key(b, 'Type'):
            continue
        if field in ('Width', 'Height'):
            before, after = (_xml_attribute(row, field) for row in (a, b))
            rule = 'standalone-binary-measured-footprint-size'
        elif field in ('OriginX', 'OriginY'):
            first_origin, last_origin = (row.child('Origin') for row in (a, b))
            if first_origin is None or last_origin is None:
                continue
            before, after = (_xml_attribute(row, field[-1]) for row in (first_origin, last_origin))
            rule = _STANDALONE_BINARY_GRID
        else:
            continue
        if (before is None or after is None or before.values == after.values
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (before, after))):
            continue
        token = _xml_wire_pair(before.path+'/@0', after.path+'/@0')
        if token in rules:
            continue
        keys = [consumer+'/'+field for consumer in consumers]

        def source_matches(measured):
            expected = units[0].from_shared(measured)
            if _number_equals(before.values[0], expected):
                return True
            if not legacy_inch_origin or field not in ('OriginX', 'OriginY') or not math.isfinite(expected):
                return False
            return Fraction(str(before.values[0])) == round(Fraction(str(expected)) / _XML_INCH_GRID) * _XML_INCH_GRID

        if all(key in paths and key in first and key in repeated
               and first[key][0] == repeated[key][0] == identity
               and source_matches(first[key][1])
               and _number_equals(after.values[0], units[1].from_shared(repeated[key][1])) for key in keys):
            rules[token] = rule
    return rules


def _standalone_xml_model_pair(before, after):
    old, new = (pattern.child('Model3D') for pattern in (before, after))
    if (old is None or new is None or any(_xml_key(old, key) != _xml_key(new, key) for key in ('Type', 'Units', 'Mirror'))
            or tuple(map(_xml_contents, old.children('Filename'))) != tuple(map(_xml_contents, new.children('Filename')))):
        return None
    return old, new


def _standalone_xml_local_length_pair(before, after, field):
    role, _, name = field.rpartition('/')
    if not role:
        identity = ('Type', 'Orientation', 'Int1', 'Int2', 'LockTypeChange')
        if any(_xml_key(before, key) != _xml_key(after, key) for key in identity):
            return None
        return before, after, 'Float'+name[-1], 1
    if role.startswith('/Holes['):
        first, last = (pattern.select(role[1:]) for pattern in (before, after))
        if len(first) != 1 or len(last) != 1:
            return None
        a, b = first[0], last[0]
        if not _same_xml_id(a, b) or any(_xml_key(a, key) != _xml_key(b, key) for key in ('Enabled', 'Locked', 'Group')):
            return None
        return a, b, name, 1
    pair = _standalone_xml_model_pair(before, after)
    if pair is None:
        return None
    old, new = pair
    if name == 'AutoHeight':
        return old, new, name, 1
    old, new = (model.child('Offset') for model in (old, new))
    return (old, new, name, -1 if name == 'Y' else 1) if old is not None and new is not None else None


def _standalone_xml_local_length_grid(old, new, paths, units, matches):
    """Measure local footprint lengths independently of the drawing frame."""
    candidates = defaultdict(set)
    for path in paths:
        match = (_FOOTPRINT_AUTO_HEIGHT.fullmatch(path) or _STANDALONE_MODEL_OFFSET.fullmatch(path)
                 or _STANDALONE_PATTERN_SPACING.fullmatch(path) or _STANDALONE_HOLE_LENGTH.fullmatch(path))
        if match is not None:
            owner = match['pattern']
            candidates[owner].add(path[len(owner):])
    if not candidates:
        return {}
    owners = tuple(map(_standalone_xml_consumers, (old, new)))
    rules = {}
    for owner, fields in candidates.items():
        a, b = old.get(owner), new.get(owner)
        if not (consumers := _standalone_xml_projected_owners(a, b, owners, matches)):
            continue
        if not a.scalar('Name') or _standalone_pattern_identity(a) != _standalone_pattern_identity(b):
            continue
        for field in fields:
            if any(consumer+field not in paths for consumer in consumers):
                continue
            pair = _standalone_xml_local_length_pair(a, b, field)
            if pair is None:
                continue
            old_owner, new_owner, name, sign = pair
            first, final = (_xml_attribute(row, name) for row in (old_owner, new_owner))
            if (first is None or final is None or first.values == final.values
                    or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (first, final))):
                continue
            shared = sign*units[0].to_shared(first.values[0])
            if abs(shared) <= _BINARY_COORDINATE_LIMIT and _number_equals(final.values[0], sign*units[1].from_shared(_wire_grid(shared))):
                rules[_xml_wire_pair(first.path+'/@0', final.path+'/@0')] = _STANDALONE_BINARY_GRID
    return rules


def _standalone_xml_wire_position(a, b, old_origin, new_origin, field, axis, units):
    first, saved = _xml_attribute(a, field), _xml_attribute(b, field)
    if first is None or saved is None or old_origin is None or new_origin is None:
        return None
    coordinates = ((first.values[0], _xml_key(old_origin, axis)), (saved.values[0], _xml_key(new_origin, axis)))
    if (all(type(value) in (int, float, Decimal) for pair in coordinates for value in pair)
            and _wire_position_matches(*(unit.to_shared(value) for unit, pair in zip(units, coordinates, strict=True)
                                         for value in pair))):
        return saved.path+'/@0'
    return None


def _standalone_libxml_binary_pad_owners(before, after, units, paths, rules):
    """Resolve LIBXML pad owners across a measured binary save."""
    if before.metadata['source_format'] != 'libxml' or after.metadata['source_format'] != 'libxml':
        return {}
    affected = {match['pattern'] for path in paths if (match := _STANDALONE_PAD.fullmatch(path.rpartition('/')[0]))}
    if not affected:
        return {}
    styles = tuple(_xml_pad_styles(document, '/Library') for document in (before, after))
    owners = {}
    for a, b in paired_standalone_xml_patterns(before, after, 'libxml'):
        if a.path != b.path or a.path not in affected or _xml_key(a, 'Type') != _xml_key(b, 'Type'):
            continue
        old, new = (_xml_records(row, 'Pads', 'Pad') for row in (a, b))

        def grid_axis(earlier, saved, old_origin, new_origin, axis):
            return (earlier.path+'/'+axis in paths and _same_xml_grid_pad(earlier, saved)
                    and _standalone_xml_wire_position(earlier, saved, old_origin, new_origin, axis, axis, units) is not None)

        keys = _xml_numbered_pad_keys(old, new, compact=True, match_unchanged=True,
                                      anchor_units=units, grid_axis=grid_axis)
        if keys is None:
            continue
        if keys[0] != keys[1]:
            changes = _libxml_pad_selector_rules(a, b, new, keys)
            if not changes:
                continue
            rules.update(changes)
        for earlier, saved in zip(old, new, strict=True):
            if (_same_xml_grid_pad(earlier, saved)
                    and all(_xml_key(pad, 'Style') in table for pad, table in zip((earlier, saved), styles, strict=True))):
                owners[earlier.path] = earlier, saved
    return owners


def standalone_xml_grid_projection(before, after, paths, *, frames=None, footprint_matches=()):
    """Match raw XML fields corresponding to verified binary-grid facts."""
    units = _xml_display_units(before, after)
    if not paths or units is None:
        return {}
    original_units, output_units = units
    old_patterns, new_patterns = (_standalone_xml_patterns(document) for document in (before, after))
    matches = {a.path: b.path for a, b in footprint_matches}
    legacy_inch_origin = original_units.units == 'inch' and before.metadata.get('source_version') == '4.3.0.5'
    rules = (_standalone_xml_projected_frames(old_patterns, new_patterns, paths, units, *frames,
                                             legacy_inch_origin=legacy_inch_origin, matches=matches)
             if frames is not None else {})
    rules.update(_standalone_xml_local_length_grid(old_patterns, new_patterns, paths, units, matches))
    libxml_pads = _standalone_libxml_binary_pad_owners(before, after, units, paths, rules)
    for path in paths:
        drawing = _STANDALONE_DRAWING.match(path)
        parent, _, field = path.rpartition('/')
        pad = _STANDALONE_PAD.fullmatch(parent) if field in ('X', 'Y', 'PadAngle') else None
        hole = _STANDALONE_HOLE.fullmatch(parent) if field in ('X', 'Y') else None
        ipc = _FOOTPRINT_IPC_POSITION.fullmatch(path)
        owner = drawing or pad or hole or ipc
        if owner is None:
            continue
        base = parent.rpartition('/Holes[1]/')[0] if hole is not None else owner['pattern']
        old, new = old_patterns.get(base), new_patterns.get(base)
        if old is None or new is None or old.path != new.path:
            continue
        role = owner[0][len(base)+1:]
        if pad is not None:
            pair = libxml_pads.get(parent) or _standalone_xml_pad_pair(old, new, role)
            if pair is None:
                continue
            if field == 'PadAngle':
                if (angle := _standalone_xml_pad_angle_grid(*pair)) is not None:
                    rules[angle] = _STANDALONE_BINARY_GRID
                continue
            axis = field
        elif hole is not None or ipc is not None:
            role = parent[len(base)+1:]
            a, b = old.select(role), new.select(role)
            if len(a) != 1 or len(b) != 1:
                continue
            pair = a[0], b[0]
            identity = ('Id', 'Locked', 'Enabled', 'Group') if hole is not None else ('Type', 'Units', 'Mirror')
            if any(_xml_key(pair[0], key) != _xml_key(pair[1], key) for key in identity):
                continue
            if ipc is not None:
                first_file, last_file = (tuple(map(_xml_contents, row.children('Filename'))) for row in pair)
                if first_file != last_file:
                    continue
            axis = field if hole is not None else ipc['axis']
        else:
            a, b = old.select(role), new.select(role)
            if len(a) != 1 or len(b) != 1:
                continue
            a, b = a[0], b[0]
            if any(_xml_key(a, k) != _xml_key(b, k) for k in ('Type', 'Layer', 'Group', 'PadId', 'AllLayers', 'Locked')):
                continue
            if field == 'Width':
                previous, saved = (_xml_attribute(row, 'LineWidth') for row in (a, b))
                if (previous is not None and saved is not None
                        and all(row.arguments[0].kind == 'number' and not row.arguments[0].unit for row in (previous, saved))):
                    shared = original_units.to_shared(previous.values[0])
                    if abs(shared) <= _BINARY_COORDINATE_LIMIT and _number_equals(saved.values[0], output_units.from_shared(_wire_grid(shared))):
                        rules[saved.path+'/@0'] = _STANDALONE_BINARY_GRID
                continue
            point = _DRAWING_POINT.fullmatch(path[drawing.end():])
            if point is None:
                continue
            index, axis = int(point['point'])-1, point['axis']
            old_points, new_points = (shape.child('Points') for shape in (a, b))
            if old_points is None or new_points is None:
                continue
            first, last = old_points.children(), new_points.children()
            if len(first) != len(last) or not 0 <= index < len(first):
                continue
            pair = first[index], last[index]
            if pair[0].kind not in ('Item', 'Point') or pair[0].path != pair[1].path:
                continue
        position = _standalone_xml_wire_position(*pair, old.child('Origin'), new.child('Origin'),
                                                 field if ipc is not None else axis, axis, units)
        if position is not None:
            rules[position] = _STANDALONE_BINARY_GRID
    return rules


def _xml_symbol_pad_users(document, styles):
    users = defaultdict(dict)
    for component in document.select('/Source/Library/Components/Component'):
        primary = None
        for index, part in enumerate(component.children('Part')):
            local = part.child('Pattern')
            part_type = _xml_key(part, 'PartType')
            connections = _xml_records(part, 'InternalConnections', 'IntCon')
            effective = _xml_key(local, 'Style') if local is not None else None
            if index == 0:
                primary = effective
            elif local is None and not connections and part_type in (None, 'Normal', 'Power'):
                effective = primary
            if effective not in styles:
                continue
            if part_type in (None, 'Normal'):
                users[effective].update((row.path, (row, ('PadId',))) for row in _xml_records(part, 'Pins', 'Pin'))
            users[effective].update((row.path, (row, ('X', 'Y'))) for row in connections)
    return users


def _xml_footprint_pad_users(pattern, *, relative=False, terminal_owner_keys=False):
    offset = len(pattern.path) if relative else 0
    users = {row.path[offset:]: (row, ('PadId',))
             for row in _xml_records(pattern, 'Shapes', 'Shape') if row.child('PadId') is not None}
    for row in _xml_records(pattern, 'Dimensions', 'Dimension'):
        selectors = []
        for side in ('1', '2'):
            mode = _xml_key(row, 'Connected'+side)
            if mode == 'Pad':
                selectors.append('SubObject'+side)
            elif mode == 'Terminal' and terminal_owner_keys:
                selectors.append('Object'+side)
        if selectors:
            users[row.path[offset:]] = (row, tuple(selectors))
    return users


def _xml_local_selector_changes(before, after, old_keys, new_keys, *, rule=_DCHXML_PAD_KEY, pair_paths=False):
    # An added user has its own structural differences. Every existing user
    # must still be accounted for before accepting a change to local keys.
    if not before.keys() <= after.keys():
        return None
    accepted = {}
    for path, (old, selectors) in before.items():
        new, projected = after[path]
        if selectors != projected:
            return None
        for selector in selectors:
            endpoint = _ENDPOINT_COMPANION.get(selector)
            if endpoint is not None and any(_xml_key(old, field + selector[-1]) != _xml_key(new, field + selector[-1])
                                            for field in (endpoint, 'Point')):
                return None
            previous, current = _xml_key(old, selector), _xml_key(new, selector)
            if (previous is not None and type(previous) is not int
                    or current is not None and type(current) is not int):
                return None
            position = old_keys.get(previous)
            if new_keys.get(current) != position or (position is None and previous != current):
                return None
            if position is not None and previous != current and (old.path == new.path or pair_paths):
                paths = (_xml_attribute(row, selector).path+'/@0' for row in (old, new))
                accepted[_xml_wire_pair(*paths)] = rule
    return accepted


def _xml_dimension_object_users(pattern, mode):
    users = {}
    for row in _xml_records(pattern, 'Dimensions', 'Dimension'):
        selectors = tuple('SubObject'+side for side in ('1', '2') if _xml_key(row, 'Connected'+side) == mode)
        if selectors:
            users[row.path[len(pattern.path):]] = (row, selectors)
    return users


def _library_xml_hole_key_projection(before, after, old_holes, new_holes):
    old, new = (tuple(_xml_key(row, 'Id') for row in rows) for rows in (old_holes, new_holes))
    if (old == new or len(old) != len(new)
            or any(any(type(key) is not int or key <= 0 for key in ids) or len(set(ids)) != len(ids)
                   for ids in (old, new))):
        return {}
    earlier, later = (_xml_dimension_object_users(pattern, 'Hole') for pattern in (before, after))
    if earlier.keys() != later.keys():
        return {}
    changes = _xml_local_selector_changes(earlier, later, {key: i for i, key in enumerate(old)},
                                           {key: i for i, key in enumerate(new)}, rule=_LIBRARY_XML_HOLE_KEYS,
                                           pair_paths=True)
    if changes is None:
        return {}
    for previous, current, a, b in zip(old, new, old_holes, new_holes, strict=True):
        if previous != current:
            old_path, new_path = (_xml_attribute(row, 'Id').path+'/@0' for row in (a, b))
            changes[_xml_wire_pair(old_path, new_path)] = _LIBRARY_XML_HOLE_KEYS
    return changes


def _library_xml_drawing_key_projection(before, after, old_drawings, new_drawings, *, allow_attached=True,
                                        pair_paths=False):
    if before.scalar('Name_Unique', '') != after.scalar('Name_Unique', ''):
        return {}, False
    old, new = (tuple(_xml_key(row, 'Id') for row in rows) for rows in (old_drawings, new_drawings))
    if old == new or new != tuple(range(1, len(new)+1)):
        return {}, False
    if any(type(key) is not int or key <= 0 for key in (*old, *new)) or len(set(old)) != len(old):
        return {}, False
    earlier, later = (_xml_dimension_object_users(pattern, 'Shape') for pattern in (before, after))
    if not allow_attached and (earlier or later):
        return {}, False
    for users, ids in ((earlier, set(old)), (later, set(new))):
        if any(_xml_key(row, key) not in ids for row, selectors in users.values() for key in selectors):
            return {}, False
    if earlier.keys() != later.keys():
        return {}, False
    changes = _xml_local_selector_changes(earlier, later, {key: i for i, key in enumerate(old)},
                                           {key: i for i, key in enumerate(new)}, rule=_LIBRARY_XML_DRAWING_KEYS,
                                           pair_paths=pair_paths)
    if changes is None:
        return {}, False
    for previous, current, a, b in zip(old, new, old_drawings, new_drawings):
        if previous != current:
            old_path, new_path = (_xml_attribute(row, 'Id').path+'/@0' for row in (a, b))
            changes[_xml_wire_pair(old_path, new_path)] = _LIBRARY_XML_DRAWING_KEYS
    return changes, bool(earlier)


def _xml_display_units(before, after):
    names = tuple(doc.metadata.get('units') for doc in (before, after))
    if all(name in UNIT_NAMES for name in names):
        return tuple(LengthUnits(name) for name in names)
    return None


def _verified_xml_pad_axis(format, units, coordinate_rules):
    if not coordinate_rules:
        return None
    frame_rules = (_STANDALONE_XML_INCH_PRECISION, _LIBRARY_XML_CENTERED_FRAME, _LIBRARY_XML_SAVED_FRAME)
    if format == 'elixml':
        frame_rules += (_LIBRARY_XML_LEGACY_BINARY_FRAME,)

    def coordinate_rule(old, new, axis):
        first, last = (_xml_attribute(row, axis) for row in (old, new))
        if first is not None and last is not None:
            return coordinate_rules.get(_xml_wire_pair(first.path+'/@0', last.path+'/@0'))
        return None

    def verify(old, new, old_origin, new_origin, axis):
        rule = coordinate_rule(old, new, axis)
        if format == 'libxml' and rule == _STANDALONE_BINARY_GRID:
            return True
        return ((_xml_same_length(old, new, axis, units) or rule in frame_rules)
                and (_xml_same_length(old_origin, new_origin, axis, units)
                     or coordinate_rule(old_origin, new_origin, axis) in frame_rules))

    return verify


def _legacy_elixml_pad_anchor_axis(units, frame_axis=None):
    """Match repeated-pad anchors from their exact six-place inch prints."""
    def verify(first, last, old_origin, new_origin, axis):
        return (all(_xml_same_length(a, b, axis, units)
                    or _xml_precision_pair(a, b, axis, include_zero=True) is not None
                    for a, b in ((old_origin, new_origin), (first, last)))
                or (frame_axis is not None and frame_axis(first, last, old_origin, new_origin, axis)))

    return verify


def _xml_repeated_pad_anchors(old_pads, new_pads, labels, repeated, units, grid_axis, *, require_distinct):
    if units is None:
        return False
    origins = tuple(rows[0].parent.parent.child('Origin') for rows in (old_pads, new_pads))
    if None in origins:
        return False
    same_origin = {axis: _xml_same_length(*origins, axis, units) for axis in 'XY'}
    locations = (set(), set())
    for old, new, label in zip(old_pads, new_pads, labels, strict=True):
        if label not in repeated:
            continue
        if (_xml_key(old, 'Side') != _xml_key(new, 'Side')
                or not all((same_origin[axis] and _xml_same_length(old, new, axis, units))
                           or (grid_axis is not None and grid_axis(old, new, *origins, axis)) for axis in 'XY')):
            return False
        if require_distinct:
            for occupied, pad in zip(locations, (old, new), strict=True):
                anchor = label, float(_xml_key(pad, 'X')), float(_xml_key(pad, 'Y'))
                if anchor in occupied:
                    return False
                occupied.add(anchor)
    return True


def _xml_numbered_pad_keys(old_pads, new_pads, *, compact, match_unchanged=False, anchor_units=None, grid_axis=None):
    if len(old_pads) != len(new_pads):
        return None
    old, new = (tuple(_xml_key(pad, 'Id') for pad in rows) for rows in (old_pads, new_pads))
    if old == new:
        if not match_unchanged:
            return None
    elif compact and new != tuple(range(1, len(new)+1)):
        return None
    if any(len(set(keys)) != len(keys) or any(type(key) is not int or key <= 0 for key in keys)
           for keys in (old, new)):
        return None
    labels = tuple(pad.scalar('Number', '') for pad in old_pads)
    if not all(labels) or labels != tuple(pad.scalar('Number', '') for pad in new_pads):
        return None
    if len(set(labels)) != len(labels):
        repeated = {label for label, amount in Counter(labels).items() if amount > 1}
        # A repeated number needs distinct anchors to map changed IDs.
        # Unchanged unique IDs already distinguish coincident pads.
        if not _xml_repeated_pad_anchors(old_pads, new_pads, labels, repeated, anchor_units, grid_axis,
                                         require_distinct=old != new):
            return None
    return old, new


def _libxml_pad_selector_rules(before, after, pads, keys):
    earlier, later = (_xml_footprint_pad_users(row, relative=True, terminal_owner_keys=True)
                      for row in (before, after))
    if earlier.keys() != later.keys():
        return {}
    old, new = keys
    result = _xml_local_selector_changes(earlier, later, {key: i for i, key in enumerate(old)},
                                      {key: i for i, key in enumerate(new)}, rule=_LIBXML_PAD_KEYS)
    if result is None:
        return {}
    for previous, current, pad in zip(old, new, pads, strict=True):
        if previous != current:
            result[_xml_attribute(pad, 'Id').path+'/@0'] = _LIBXML_PAD_KEYS
    return result


def libxml_serialized_pad_keys(before, after, *, grid_axis=None):
    """Verify local pad keys against each owning pattern and its saved selectors."""
    anchor_units = _xml_display_units(before, after)
    accepted = {}
    for old, new in paired_standalone_xml_patterns(before, after, 'libxml'):
        if _xml_key(old, 'Type') != _xml_key(new, 'Type'):
            continue
        first, last = (_xml_records(row, 'Pads', 'Pad') for row in (old, new))
        keys = _xml_numbered_pad_keys(first, last, compact=True, anchor_units=anchor_units, grid_axis=grid_axis)
        if keys is not None:
            accepted.update(_libxml_pad_selector_rules(old, new, last, keys))
    return accepted


def dchxml_serialized_pad_keys(before, after):
    """Prove isolated Pad.Id and selector changes from the lexical trees."""
    scope = '/Source/Library/Library/Patterns/Pattern'
    original = {node.path: node for node in before.select(scope)}
    written = after.select(scope)
    original_styles = Counter(_xml_key(row, 'PatternStyle') for row in original.values())
    written_styles = Counter(_xml_key(row, 'PatternStyle') for row in written)
    out = {}
    for pattern in written:
        old = original.get(pattern.path)
        if old is None:
            continue
        style = _xml_key(pattern, 'PatternStyle')
        if (not isinstance(style, str) or style != _xml_key(old, 'PatternStyle')
                or original_styles[style] != 1 or written_styles[style] != 1):
            continue
        old_name, new_name = old.child('Name'), pattern.child('Name')
        if old_name is None or new_name is None or _xml_contents(old_name) != _xml_contents(new_name):
            continue
        a, b = (_xml_records(row, 'Pads', 'Pad') for row in (old, pattern))
        old_ids, new_ids = (tuple(_xml_key(row, 'Id') for row in rows) for rows in (a, b))
        if (old_ids == new_ids or len(a) != len(b) or new_ids != tuple(range(1, len(b)+1))
                or any(type(key) is not int or key < 0 for key in old_ids) or len(set(old_ids)) != len(a)):
            continue
        if any(_xml_contents(left, ('Id',)) != _xml_contents(right, ('Id',)) for left, right in zip(a, b)):
            continue
        out[style] = (old, pattern, old_ids, new_ids, b)
    if not out:
        return {}
    users_before, users_after = (_xml_symbol_pad_users(document, out) for document in (before, after))
    accepted = {}
    for style, (old, new, old_ids, new_ids, pads) in out.items():
        if style not in users_before or style not in users_after:
            continue
        old_users = users_before[style] | _xml_footprint_pad_users(old)
        new_users = users_after[style] | _xml_footprint_pad_users(new)
        changes = _xml_local_selector_changes(old_users, new_users,
            {key: position for position, key in enumerate(old_ids)},
            {key: position for position, key in enumerate(new_ids)})
        if changes is None:
            continue
        accepted.update(changes)
        for first, later, row in zip(old_ids, new_ids, pads):
            if first != later:
                accepted[_xml_attribute(row, 'Id').path+'/@0'] = _DCHXML_PAD_KEY
    return accepted


def _elixml_attachments(document):
    definitions = defaultdict(list)
    for pattern in document.select('/Library/Library/Patterns/Pattern'):
        definitions[_xml_key(pattern, 'PatternStyle')].append(pattern)

    users = defaultdict(list)
    for component in document.select('/Library/Components/Component'):
        primary = component.child('Part')
        attachment = primary.child('Pattern') if primary is not None else None
        if attachment is not None:
            users[_xml_key(attachment, 'Style')].append(component)

    return {tuple(row.path for row in rows): (definitions[key][0], rows)
            for key, rows in users.items() if isinstance(key, str) and len(definitions[key]) == 1}


def _elixml_component_pad_users(component):
    parts = component.children('Part')
    primary = parts[0]
    name = primary.scalar('Name', '')
    if not name or any(row.child('Pattern') is not None or row.child('InternalConnections') is not None
                       for row in parts[1:]):
        return None, {}
    identity = [(component.path, name, _xml_key(primary, 'RefDes'), len(parts))]
    users = {}
    for part in parts:
        pins = _xml_records(part, 'Pins', 'Pin')
        identity.append((part.path, part.scalar('PartName', ''), _xml_key(part, 'PartType'), len(pins)))
        for pin in pins:
            identity.append((pin.scalar('Name', ''), pin.scalar('PadNumber', ''),
                             tuple(_xml_key(pin, key) for key in ('Type', 'ElectricType', 'Orientation'))))
            users[pin.path] = (pin, ('PadId',))
    users.update((row.path, (row, ('X', 'Y'))) for row in _xml_records(primary, 'InternalConnections', 'IntCon'))
    return identity, users


def _elixml_footprint_pad_projection(old, new, *, compact, match_unchanged, anchor_units=None, grid_axis=None):
    name = old.scalar('Name', '')
    if (not name or name != new.scalar('Name', '')
            or old.scalar('Name_Unique', '') != new.scalar('Name_Unique', '')):
        return None
    before, after = (_xml_records(row, 'Pads', 'Pad') for row in (old, new))
    keys = _xml_numbered_pad_keys(before, after, compact=compact, match_unchanged=match_unchanged,
                                 anchor_units=anchor_units, grid_axis=grid_axis)
    if keys is None:
        return None
    first, last = (_xml_footprint_pad_users(row, relative=True, terminal_owner_keys=True) for row in (old, new))
    if first.keys() != last.keys():
        return None
    old_keys, new_keys = ({key: i for i, key in enumerate(sequence)} for sequence in keys)
    syntax = _xml_local_selector_changes(first, last, old_keys, new_keys, rule=_ELIXML_PAD_KEYS, pair_paths=True)
    if syntax is None:
        return None
    changed = []
    for index, (previous, current, old_pad, new_pad) in enumerate(zip(*keys, before, after, strict=True), 1):
        if previous != current:
            changed.append(index)
            first, last = (_xml_attribute(row, 'Id').path+'/@0' for row in (old_pad, new_pad))
            syntax[_xml_wire_pair(first, last)] = _ELIXML_PAD_KEYS
    return old_keys, new_keys, changed, syntax


def _projected_elixml_pin_without_target(before, after, old_keys, new_keys, source):
    if before.kind != 'Pin' or after.kind != 'Pin' or before.path != after.path:
        return False
    old, new = (_xml_key(pin, 'PadId') for pin in (before, after))
    unassigned = elixml_unassigned_pad_spelling(before, after)
    unavailable = (type(old) is type(new) is int and 1 <= old <= len(new_keys) < new
                   and old not in old_keys and new not in new_keys)
    if not unassigned and not unavailable:
        return False
    xml_part = before.parent.parent
    source_parts = source.select(xml_part.path.replace('/Part[', '/Parts[1]/Part['))
    if len(source_parts) != 1:
        return False
    xml_pins = before.parent.children('Pin')
    pins = [pin for pin in source_parts[0].select('Pins/Pin') if pin['Enabled']]
    if len(pins) != len(xml_pins):
        return False
    pin = pins[xml_pins.index(before)]
    if (pin['Name'].split('\0', 1)[0] != before.scalar('Name', '')
            or pin['StringNumber'] != before.scalar('PadNumber', '')):
        return False
    value = pin.get('Pad')
    if unassigned:
        return value is None
    return isinstance(value, UnresolvedReference) and value.selectors == {'Index': old}


def _elixml_pad_projections(before, after, *, match_unchanged=False, grid_axis=None, geometry_source=None):
    """Follow each component's attachment and prove its local pad correspondence."""
    uses = tuple({row.path: (pattern, row, owners)
                  for owners, (pattern, components) in _elixml_attachments(tree).items() for row in components}
                 for tree in (before, after))
    compact = after.metadata.get('source_version') != '5.3.5.1'
    anchor_units = _xml_display_units(before, after)
    footprints = {}
    complete_owners = defaultdict(set)
    verified = {}
    accepted = {}
    for owner in uses[0].keys() & uses[1].keys():
        (old, earlier, old_group), (new, later, new_group) = (use[owner] for use in uses)
        pair = old.path, new.path
        if pair not in footprints:
            footprints[pair] = _elixml_footprint_pad_projection(old, new, compact=compact,
                                                               match_unchanged=match_unchanged,
                                                               anchor_units=anchor_units, grid_axis=grid_axis)
        proof = footprints[pair]
        if proof is None:
            continue
        old_keys, new_keys, changed, _ = proof
        first, first_pins = _elixml_component_pad_users(earlier)
        last, last_pins = _elixml_component_pad_users(later)
        if first is None or first != last:
            continue
        if first_pins.keys() != last_pins.keys():
            continue
        changes = _xml_local_selector_changes(first_pins, last_pins, old_keys, new_keys, rule=_ELIXML_PAD_KEYS)
        if changes is None and geometry_source is not None:
            # The warning and selector value keep their own comparison. A proved
            # empty or unavailable selector leaves the pad correspondence intact.
            comparable = {path: use for path, use in first_pins.items()
                          if not _projected_elixml_pin_without_target(use[0], last_pins[path][0], old_keys, new_keys,
                                                                     geometry_source)}
            if len(comparable) != len(first_pins):
                changes = _xml_local_selector_changes(comparable, last_pins, old_keys, new_keys, rule=_ELIXML_PAD_KEYS)
        if changes is None:
            continue
        accepted.update(changes)
        verified[owner+'/Pattern[1]'] = changed
        if old.path == new.path and old_group == new_group:
            complete_owners[old_group].add(owner)
    for group, matched in complete_owners.items():
        if len(matched) == len(group):
            old_path = uses[0][group[0]][0].path
            accepted.update(footprints[old_path, old_path][3])
    return verified, accepted


def elixml_serialized_pad_keys(before, after, *, coordinate_rules=None):
    """Account for different local keys when their attached pad targets agree."""
    grid_axis = _verified_xml_pad_axis('elixml', _xml_display_units(before, after), coordinate_rules)
    _, accepted = _elixml_pad_projections(before, after, grid_axis=grid_axis)
    return accepted


def _xml_value(node, omit_index_from=()):
    if node is None:
        return None
    content = node.text or ''
    attributes = tuple(sorted((key, value) for key, value in node.attrib.items()
                              if key != 'Index' or node.tag not in omit_index_from))
    return (node.tag, attributes, content if not len(node) or content.strip() else '',
            node.tail if node.tail and node.tail.strip() else '',
            tuple(_xml_value(child, omit_index_from) for child in node))


def _symbol_style(component, part):
    # Keep physical pattern associations and every reusable part field exact.
    # Placed labels and pin-number visibility are checked separately.
    pattern = part.find('Pattern')
    if pattern is None:
        pattern = component.find('Part/Pattern')
    return (tuple(sorted((name, value) for name, value in part.attrib.items()
                         if name not in ('RefDes', 'ShowNumbers', 'SubFolderIndex'))),
            _xml_value(pattern), tuple(_xml_value(child) for child in part
                if child.tag not in (*_PLACEMENT_FIELDS, 'Pattern', 'Datasheet')))


def _placed_style_field(part, name):
    node = part.find(name)
    if name in ('Name', 'Value') and (node is None or not (node.text or '') and not node.attrib and not len(node)):
        return None
    return _xml_value(node)


def _category_entry(scope, path, index, name):
    if scope is None or index is None or not index.isdecimal() or not name:
        return None
    entries = [item for item in scope.findall(path) if item.get('Index') == index]
    return entries[0] if len(entries) == 1 and entries[0].findtext('Name') == name else None


def _catalogued_category(selection, categories):
    category = _category_entry(categories, 'Category', selection.get('Index'), selection.findtext('Name'))
    if category is None:
        return False
    for row in selection.findall('CategoryTypes/CategoryType'):
        kind = row.find('Type')
        if kind is None:
            return False
        entry = _category_entry(category, 'Types/Type', kind.get('Index'), kind.text)
        if entry is None:
            return False
        subtype = row.find('SubType')
        if subtype is not None and _category_entry(entry, 'SubTypes/SubType', subtype.get('Index'), subtype.text) is None:
            return False
    return True


def _copied_placement_fields(part, base, users, categories):
    prefix = part.get('RefDes', '')
    if prefix != base.get('RefDes', '') and not any(
        prefix == (user.findtext('RefDes') or '').rstrip('0123456789 ') for user in users
    ):
        return False
    for field in _PLACEMENT_FIELDS:
        value = _placed_style_field(part, field)
        if any(value == _placed_style_field(other, field) for other in (base, *users)):
            continue
        if field != 'Category' or value is None:
            return False
        # A cached copy has library catalogue keys. Its placed counterpart
        # keeps its own indices. Verify both the labels and the new key targets.
        category = part.find(field)
        if not _catalogued_category(category, categories):
            return False
        names = _xml_value(category, _CATEGORY_INDEX_TAGS)
        if not any(names == _xml_value(placed.find(field), _CATEGORY_INDEX_TAGS) for placed in users):
            return False
    return True


def _same_placed_datasheet(before, after, part, link):
    descriptor = before.get('PartDescriptor', '')
    return (part.get('ComponentPart', '0') == '0' and part.find('Datasheet') is None
            and before.get('RefDes') == after.get('RefDes') == (part.findtext('RefDes') or '')
            and before.get('PartNumber') == after.get('PartNumber')
            and str(after.get('PartNumber')) == part.get('PartNumber', '0')
            and descriptor == after.get('PartDescriptor', '') == part.findtext('PartRefDes', descriptor)
            and before.get('Datasheet') == after.get('Datasheet') == link)


def _active_source_slots(before, after, old_slots, new_slots, count):
    old_links, new_links = before.select(_ACTIVE_CACHE), after.select(_ACTIVE_CACHE)
    if (not 0 < count <= len(old_slots) or len(old_links) < count or len(new_links) != count
            or any(document.one('/Schematic')['DesignCache_Count'] != count - 1
                   for document in (before, after))):
        return ()
    old = tuple(link.target('Slot') for link in old_links[:count])
    members = {slot.path for slot in old_slots}
    if any(slot is None or slot.path not in members for slot in old) or len({slot.path for slot in old}) != count:
        return ()
    if any(link.target('Slot') != slot for link, slot in zip(new_links, new_slots)):
        return ()
    return old


def _same_symbol_geometry(old, new, units, *, placed=False):
    def fields_match(a, b, names):
        return all(a.get(name) == b.get(name) for name in names)

    def lengths_match(a, b, names):
        for name in names:
            x, y = a[name], b[name]
            if x != y and units.to_shared(units.from_shared(x)) != y:
                return False
        return True

    if not lengths_match(old, new, ('Width', 'Height', 'Origin_X', 'Origin_Y')):
        return False
    if placed and (not fields_match(old, new, ('PartType', 'Type')) or not lengths_match(old, new, ('X', 'Y'))):
        return False
    old_pins, new_pins = ([pin for pin in part.select('Pins/Pin') if pin['Enabled']] for part in (old, new))
    if len(old_pins) != len(new_pins) or any(
        not fields_match(a, b, ('Name', 'StringNumber', 'Type', 'Orientation', 'ElectricType'))
        or not lengths_match(a, b, ('X', 'Y', 'Length')) for a, b in zip(old_pins, new_pins)
    ):
        return False
    if placed:
        for a, b in zip(old_pins, new_pins):
            for role in ('Pad', 'Net'):
                x, y = a.get(role), b.get(role)
                if getattr(x, 'path', x) != getattr(y, 'path', y):
                    return False
    old_drawings, new_drawings = (
        [shape for shape in part.select('Shapes/Shape')
         if shape['Enabled'] and not (placed and shape['MarkingGenerated'])]
        for part in (old, new)
    )
    if len(old_drawings) != len(new_drawings):
        return False
    for a, b in zip(old_drawings, new_drawings):
        if a['Type'] != b['Type']:
            return False
        old_points, new_points = a.select('Points_New/pt'), b.select('Points_New/pt')
        if len(old_points) != len(new_points) or any(
            not lengths_match(x, y, ('X', 'Y')) for x, y in zip(old_points, new_points)
        ):
            return False
    return True


def _same_cached_symbol(old, new, units):
    identity = ('Name', 'PartName', 'RefDes', 'PartType', 'Type', 'SubfolderIndex', 'Value')
    return all(old.get(name) == new.get(name) for name in identity) and _same_symbol_geometry(old, new, units)


def legacy_datasheet_styles(before, after, left, right, data):
    """Identify added cache facts explained by an older DCHXML placement link."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    if not any(path not in left and fact == ('record', '', 'LibrarySlot') for path, fact in right.items()):
        return {}
    old_slots, new_slots = before.select(_CACHE_SLOTS), after.select(_CACHE_SLOTS)
    old_styles, new_styles = before.select(_COMPONENT_STYLES), after.select(_COMPONENT_STYLES)
    prior = len(old_slots) + len(old_styles)
    outputs = [*new_slots, *new_styles]
    if prior >= len(outputs):
        return {}
    try:
        root = ET.fromstring(data)
    except ET.ParseError:
        return {}
    components = root.findall('Library/Components/Component')
    categories = root.find('Library[@Type="DipTrace-ComponentLibrary"]/Categories')
    style_ids = {node.get('ComponentStyle') for node in components}
    cache = root.find('Schematic/DesignCache')
    if (len(components) != len(outputs) or len(style_ids) != len(components) or None in style_ids
            or cache is None or not cache.get('Count', '').isdigit()):
        return {}
    count = int(cache.attrib['Count'])
    active = _active_source_slots(before, after, old_slots, new_slots, count)
    if not active:
        return {}
    try:
        units = LengthUnits(root.attrib['Units'])
    except (KeyError, ValueError):
        return {}
    placements = root.findall('Schematic/Components/Part')
    old_placed, new_placed = before.select(_PLACEMENTS), after.select(_PLACEMENTS)
    if len(placements) != len(old_placed) or len(placements) != len(new_placed):
        return {}
    users = defaultdict(list)
    for index, part in enumerate(placements):
        users[part.get('ComponentStyle')].append((index, part))
    reusable = defaultdict(list)
    existing = set()
    for index, component in enumerate(components[:prior]):
        parts = component.findall('Part')
        existing.update((_symbol_style(component, part), part.findtext('Datasheet') or '') for part in parts)
        if index < count:
            old_parts = active[index].select('Definition/Part')
            new_parts = new_slots[index].select('Definition/Part')
            if len(parts) != len(old_parts) or len(parts) != len(new_parts):
                continue
            for part, old, new in zip(parts, old_parts, new_parts):
                if not part.findtext('Datasheet') and not old.get('Datasheet') and not new.get('Datasheet'):
                    reusable[_symbol_style(component, part)].append((part, old, new))
    candidates = []
    appended = Counter((_symbol_style(component, part), part.findtext('Datasheet') or '')
                       for component in components[prior:] for part in component.findall('Part'))
    for index, component in enumerate(components[prior:], start=prior):
        records = users.get(component.attrib['ComponentStyle'], ())
        if (component.attrib.keys() != {'ComponentStyle'} or len(component) != 1
                or component[0].tag != 'Part' or not records):
            continue
        part = component[0]
        links = part.findall('Datasheet')
        if 'SubFolderIndex' in part.attrib or len(links) != 1 or links[0].attrib or len(links[0]) or not links[0].text:
            continue
        link = links[0].text
        signature = _symbol_style(component, part)
        if (signature, link) in existing or appended[signature, link] != 1 or signature not in reusable:
            continue
        if not all(_same_placed_datasheet(old_placed[n], new_placed[n], placed, link)
                   and _same_symbol_geometry(old_placed[n], new_placed[n], units, placed=True)
                   for n, placed in records):
            continue
        placed = tuple(p for _, p in records)
        if not any(all(user.get('ShowNumbers') in ('Show', 'Hide')
                       or part.get('ShowNumbers') == base.get('ShowNumbers') for user in placed)
                   and _copied_placement_fields(part, base, placed, categories)
                   and _same_cached_symbol(old, new, units)
                   for base, old, new in reusable[signature]):
            continue
        path = outputs[index].path
        if path + '/@record' in left or right.get(path + '/Index') != ('integer', '', index - count):
            continue
        candidates.append(path + '/')
    prefixes = tuple(candidates)
    accepted = {path: _DATASHEET_STYLE_RULE for path in right.keys() - left.keys() if path.startswith(prefixes)}
    if candidates and len(candidates) == len(new_styles) and not old_styles:
        parent = new_styles[0].parent
        path = parent.path + '/@record'
        if path in right and path not in left:
            accepted[path] = _DATASHEET_STYLE_RULE
    return accepted
