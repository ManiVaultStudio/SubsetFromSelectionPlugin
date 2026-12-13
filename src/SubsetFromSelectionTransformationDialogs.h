#pragma once

#include <QButtonGroup>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QVBoxLayout>

/** Choices presented by the extended subset creation dialog. */
struct SubsetOptions
{
    bool includeChildren;     /**< Copy point and cluster child datasets. */
    bool createSubsetAsChild; /**< Parent the subset to the input dataset. */
};

/** Collects child dataset and placement options for an extended subset. */
class TransformationDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TransformationDialog(QWidget* parent = nullptr) : QDialog(parent)
    {
        setWindowTitle("Create subset from Selection");
        auto* layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel("This will create a subset dataset based on selected indices for the dataset."));

        auto* childrenGroup = new QGroupBox("Child Datasets", this);
        auto* childrenLayout = new QHBoxLayout(childrenGroup);
        _includeChildren = new QRadioButton("Include children", childrenGroup);
        _excludeChildren = new QRadioButton("Exclude children", childrenGroup);
        _excludeChildren->setChecked(true);

        auto* childrenButtonGroup = new QButtonGroup(this);
        childrenButtonGroup->addButton(_includeChildren);
        childrenButtonGroup->addButton(_excludeChildren);
        childrenLayout->addWidget(_includeChildren);
        childrenLayout->addWidget(_excludeChildren);
        layout->addWidget(childrenGroup);

        auto* subsetGroup = new QGroupBox("Subset Placement", this);
        auto* subsetLayout = new QHBoxLayout(subsetGroup);
        _createSubsetAsChild = new QRadioButton("Create subset as child of parent", subsetGroup);
        _createSubsetSeparate = new QRadioButton("Create subset as separate dataset", subsetGroup);
        _createSubsetSeparate->setChecked(true);

        auto* subsetButtonGroup = new QButtonGroup(this);
        subsetButtonGroup->addButton(_createSubsetAsChild);
        subsetButtonGroup->addButton(_createSubsetSeparate);
        subsetLayout->addWidget(_createSubsetAsChild);
        subsetLayout->addWidget(_createSubsetSeparate);
        layout->addWidget(subsetGroup);

        auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttonBox);

        // Child datasets attach to the new subset, so placement does not apply when copying children.
        connect(_includeChildren, &QRadioButton::toggled, this,
                [this](bool checked)
                {
                    if (!checked)
                        return;

                    _createSubsetSeparate->setChecked(true);
                    _createSubsetAsChild->setEnabled(false);
                    _createSubsetSeparate->setEnabled(false);
                });
        connect(_excludeChildren, &QRadioButton::toggled, this,
                [this](bool checked)
                {
                    if (!checked)
                        return;

                    _createSubsetAsChild->setEnabled(true);
                    _createSubsetSeparate->setEnabled(true);
                });
    }

    /** Returns whether child datasets will be copied. */
    bool includeChildren() const
    {
        return _includeChildren->isChecked();
    }

    /** Returns whether the subset will be parented to the input dataset. */
    bool createSubsetAsChild() const
    {
        return _createSubsetAsChild->isChecked();
    }

    /** Returns the selected options. */
    SubsetOptions getOptions() const
    {
        return {includeChildren(), createSubsetAsChild()};
    }

private:
    QRadioButton* _includeChildren;
    QRadioButton* _excludeChildren;
    QRadioButton* _createSubsetAsChild;
    QRadioButton* _createSubsetSeparate;
};
