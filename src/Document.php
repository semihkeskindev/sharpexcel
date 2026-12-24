<?php

/** Document information: author, title, subject... */
class PHPExcel_DocumentProperties
{
    const PROPERTY_TYPE_BOOLEAN = 'b';
    const PROPERTY_TYPE_INTEGER = 'i';
    const PROPERTY_TYPE_FLOAT = 'f';
    const PROPERTY_TYPE_DATE = 'd';
    const PROPERTY_TYPE_STRING = 's';
    const PROPERTY_TYPE_UNKNOWN = 'u';

    /** Type names used in files (docProps/custom.xml) */
    private const TYPES = [
        'i1' => 'i', 'i2' => 'i', 'i4' => 'i', 'i8' => 'i', 'int' => 'i', 'ui1' => 'i', 'ui2' => 'i', 'ui4' => 'i', 'ui8' => 'i', 'uint' => 'i',
        'r4' => 'f', 'r8' => 'f', 'decimal' => 'f', 'lpstr' => 's', 'lpwstr' => 's', 'bstr' => 's', 'date' => 'd', 'filetime' => 'd', 'bool' => 'b',
    ];

    /** @var array */
    private $values = [
        'creator' => '', 'lastModifiedBy' => '', 'title' => '', 'subject' => '', 'description' => '',
        'keywords' => '', 'category' => '', 'company' => '', 'manager' => '',
    ];

    /** @var array<string, array{value: mixed, type: string}> */
    private $custom = [];

    public function __construct()
    {
        $this->values['created'] = $this->values['modified'] = time();
    }

    /** @internal */
    public function export(): array
    {
        $custom = [];
        foreach ($this->custom as $name => $property) {
            $custom[] = ['name' => (string) $name] + $property;
        }

        return $this->values + ['custom' => $custom];
    }

    /** @internal */
    public function import(array $values): void
    {
        $this->values = array_intersect_key($values, $this->values) + $this->values;
        $this->custom = [];
        foreach ($values['custom'] as $property) {
            $value = $property['type'] === self::PROPERTY_TYPE_INTEGER ? (int) $property['value'] : $property['value'];
            $this->custom[$property['name']] = ['value' => $value, 'type' => $property['type']];
        }
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = (string) $value;

        return $this;
    }

    /** @param int|string|null $value timestamp or "2026-12-24 10:00"; null means now */
    private function setTime(string $name, $value): self
    {
        if ($value === null) {
            $value = time();
        } elseif (is_string($value)) {
            $value = is_numeric($value) ? (int) $value : (int) strtotime($value);
        }
        $this->values[$name] = (int) $value;

        return $this;
    }

    public function getCreator()
    {
        return $this->values['creator'];
    }

    public function setCreator($pValue = '')
    {
        return $this->set('creator', $pValue);
    }

    public function getLastModifiedBy()
    {
        return $this->values['lastModifiedBy'];
    }

    public function setLastModifiedBy($pValue = '')
    {
        return $this->set('lastModifiedBy', $pValue);
    }

    public function getCreated()
    {
        return $this->values['created'];
    }

    public function setCreated($pValue = null)
    {
        return $this->setTime('created', $pValue);
    }

    public function getModified()
    {
        return $this->values['modified'];
    }

    public function setModified($pValue = null)
    {
        return $this->setTime('modified', $pValue);
    }

    public function getTitle()
    {
        return $this->values['title'];
    }

    public function setTitle($pValue = '')
    {
        return $this->set('title', $pValue);
    }

    public function getDescription()
    {
        return $this->values['description'];
    }

    public function setDescription($pValue = '')
    {
        return $this->set('description', $pValue);
    }

    public function getSubject()
    {
        return $this->values['subject'];
    }

    public function setSubject($pValue = '')
    {
        return $this->set('subject', $pValue);
    }

    public function getKeywords()
    {
        return $this->values['keywords'];
    }

    public function setKeywords($pValue = '')
    {
        return $this->set('keywords', $pValue);
    }

    public function getCategory()
    {
        return $this->values['category'];
    }

    public function setCategory($pValue = '')
    {
        return $this->set('category', $pValue);
    }

    public function getCompany()
    {
        return $this->values['company'];
    }

    public function setCompany($pValue = '')
    {
        return $this->set('company', $pValue);
    }

    public function getManager()
    {
        return $this->values['manager'];
    }

    public function setManager($pValue = '')
    {
        return $this->set('manager', $pValue);
    }

    /** @return string[] names of the custom properties */
    public function getCustomProperties()
    {
        return array_map('strval', array_keys($this->custom));
    }

    public function isCustomPropertySet($propertyName)
    {
        return isset($this->custom[$propertyName]);
    }

    public function getCustomPropertyValue($propertyName)
    {
        return $this->custom[$propertyName]['value'] ?? null;
    }

    public function getCustomPropertyType($propertyName)
    {
        return $this->custom[$propertyName]['type'] ?? null;
    }

    /** @param string|null $propertyType PROPERTY_TYPE_*; derived from the value if not given */
    public function setCustomProperty($propertyName, $propertyValue = '', $propertyType = null)
    {
        if (!in_array($propertyType, [self::PROPERTY_TYPE_INTEGER, self::PROPERTY_TYPE_FLOAT, self::PROPERTY_TYPE_STRING, self::PROPERTY_TYPE_DATE, self::PROPERTY_TYPE_BOOLEAN], true)) {
            $propertyType = is_float($propertyValue) ? self::PROPERTY_TYPE_FLOAT
                : (is_int($propertyValue) ? self::PROPERTY_TYPE_INTEGER : (is_bool($propertyValue) ? self::PROPERTY_TYPE_BOOLEAN : self::PROPERTY_TYPE_STRING));
        }
        if ($propertyType === self::PROPERTY_TYPE_DATE && !is_numeric($propertyValue)) {
            $propertyValue = $propertyValue instanceof DateTimeInterface ? $propertyValue->getTimestamp() : (int) strtotime((string) $propertyValue);
        }
        $this->custom[$propertyName] = ['value' => $propertyValue, 'type' => $propertyType];

        return $this;
    }

    /** Converts the text in the file to a value according to its type. */
    public static function convertProperty($propertyValue, $propertyType)
    {
        switch (self::convertPropertyType($propertyType)) {
            case self::PROPERTY_TYPE_INTEGER:
                return (int) $propertyValue;
            case self::PROPERTY_TYPE_FLOAT:
                return (float) $propertyValue;
            case self::PROPERTY_TYPE_DATE:
                return strtotime($propertyValue);
            case self::PROPERTY_TYPE_BOOLEAN:
                return $propertyValue == 'true';
        }

        return $propertyType === 'empty' ? '' : ($propertyType === 'null' ? null : $propertyValue);
    }

    public static function convertPropertyType($propertyType)
    {
        return self::TYPES[$propertyType] ?? self::PROPERTY_TYPE_UNKNOWN;
    }

    public function __clone()
    {
    }
}

/** Lock for the structure of the workbook. The password prevents editing; it does not encrypt the content. */
class PHPExcel_DocumentSecurity
{
    /** @var array */
    private $values = ['lockStructure' => false, 'lockWindows' => false, 'password' => ''];

    /** @var bool */
    private $lockRevision = false;

    /** @var string */
    private $revisionsPassword = '';

    public function __construct()
    {
    }

    /** @internal */
    public function export(): array
    {
        return $this->values;
    }

    /** @internal */
    public function import(array $values): void
    {
        $this->values = array_intersect_key($values, $this->values) + $this->values;
    }

    public function isSecurityEnabled()
    {
        return $this->lockRevision || $this->values['lockStructure'] || $this->values['lockWindows'];
    }

    public function getLockRevision()
    {
        return $this->lockRevision;
    }

    /** The lock for change tracking is only stored, not written to the file. */
    public function setLockRevision($pValue = false)
    {
        $this->lockRevision = (bool) $pValue;

        return $this;
    }

    public function getLockStructure()
    {
        return $this->values['lockStructure'];
    }

    public function setLockStructure($pValue = false)
    {
        $this->values['lockStructure'] = (bool) $pValue;

        return $this;
    }

    public function getLockWindows()
    {
        return $this->values['lockWindows'];
    }

    public function setLockWindows($pValue = false)
    {
        $this->values['lockWindows'] = (bool) $pValue;

        return $this;
    }

    public function getRevisionsPassword()
    {
        return $this->revisionsPassword;
    }

    public function setRevisionsPassword($pValue = '', $pAlreadyHashed = false)
    {
        $this->revisionsPassword = PHPExcel_Shared_PasswordHasher::stored($pValue, $pAlreadyHashed);

        return $this;
    }

    /** 16-bit hash of the password. */
    public function getWorkbookPassword()
    {
        return $this->values['password'];
    }

    public function setWorkbookPassword($pValue = '', $pAlreadyHashed = false)
    {
        $this->values['password'] = PHPExcel_Shared_PasswordHasher::stored($pValue, $pAlreadyHashed);

        return $this;
    }

    public function __clone()
    {
    }
}
